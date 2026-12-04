#include "loopback.h"

#include <audioclient.h>
#include <ks.h>
#include <ksmedia.h>
#include <wrl/client.h>

#include <cwchar>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <memory>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace {

constexpr DWORD duration_ms = 3000;
constexpr int search_ms = 200;
using MixFormat = std::unique_ptr<WAVEFORMATEX, decltype(&CoTaskMemFree)>;

HRESULT open_capture(IMMDevice& device, HANDLE ready, ComPtr<IAudioClient>& stream,
                     ComPtr<IAudioCaptureClient>& capture, MixFormat& format) {
    HRESULT result = device.Activate(__uuidof(IAudioClient), CLSCTX_INPROC_SERVER, nullptr,
                                     reinterpret_cast<void**>(stream.GetAddressOf()));
    if (FAILED(result)) return result;
    WAVEFORMATEX* raw_format = nullptr;
    result = stream->GetMixFormat(&raw_format);
    if (FAILED(result)) return result;
    format.reset(raw_format);
    result = stream->Initialize(AUDCLNT_SHAREMODE_SHARED,
                                AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK,
                                0, 0, format.get(), nullptr);
    if (FAILED(result)) return result;
    result = stream->SetEventHandle(ready);
    if (FAILED(result)) return result;
    return stream->GetService(IID_PPV_ARGS(capture.GetAddressOf()));
}

bool is_float_mix(const WAVEFORMATEX& format) {
    if (format.nSamplesPerSec == 0 || format.nChannels == 0 || format.wBitsPerSample != 32 ||
        format.nBlockAlign != format.nChannels * sizeof(float)) return false;
    if (format.wFormatTag == WAVE_FORMAT_IEEE_FLOAT) return true;
    return format.wFormatTag == WAVE_FORMAT_EXTENSIBLE &&
        format.cbSize >= sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX) &&
        IsEqualGUID(reinterpret_cast<const WAVEFORMATEXTENSIBLE&>(format).SubFormat,
                    KSDATAFORMAT_SUBTYPE_IEEE_FLOAT);
}

struct Envelope {
    struct Bin { double energy = 0; UINT32 frames = 0; };
    std::array<Bin, duration_ms> bins{};

    void add(const BYTE* data, UINT32 frames, DWORD flags, UINT64 timestamp, double start_ms,
             const WAVEFORMATEX& format) {
        if (timestamp == 0 || (flags & AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR)) return;
        const double first_ms = static_cast<double>(timestamp) / 10000.0 - start_ms;
        const double ms_per_frame = 1000.0 / format.nSamplesPerSec;
        for (UINT32 frame = 0; frame < frames; ++frame) {
            const double time = first_ms + frame * ms_per_frame;
            if (time < 0 || time >= duration_ms) continue;
            auto& bin = bins[static_cast<size_t>(time)];
            if (!(flags & AUDCLNT_BUFFERFLAGS_SILENT)) {
                const BYTE* sample = data + static_cast<size_t>(frame) * format.nBlockAlign;
                for (WORD channel = 0; channel < format.nChannels; ++channel) {
                    float value;
                    std::memcpy(&value, sample + channel * sizeof(float), sizeof(value));
                    bin.energy += static_cast<double>(value) * value;
                }
            }
            ++bin.frames;
        }
    }
};

double match_score(const Envelope& source, const Envelope& target, int delay) {
    double x_sum = 0, y_sum = 0, x2 = 0, y2 = 0, xy = 0;
    int count = 0;
    for (int i = search_ms; i < static_cast<int>(duration_ms) - search_ms; ++i) {
        const auto& a = source.bins[i];
        const auto& b = target.bins[i + delay];
        if (a.frames == 0 || b.frames == 0) continue;
        const double x = std::sqrt(a.energy / a.frames);
        const double y = std::sqrt(b.energy / b.frames);
        x_sum += x;
        y_sum += y;
        x2 += x * x;
        y2 += y * y;
        xy += x * y;
        ++count;
    }
    if (count < 500) return -1;
    const double variance_x = x2 - x_sum * x_sum / count;
    const double variance_y = y2 - y_sum * y_sum / count;
    if (variance_x <= 1e-9 || variance_y <= 1e-9) return -1;
    return (xy - x_sum * y_sum / count) / std::sqrt(variance_x * variance_y);
}

bool report_offset(const Envelope& source, const Envelope& target) {
    std::array<double, 2 * search_ms + 1> scores{};
    int best = 0;
    for (int i = 0; i < static_cast<int>(scores.size()); ++i) {
        scores[i] = match_score(source, target, i - search_ms);
        if (scores[i] > scores[best]) best = i;
    }
    // shortcut: search a short range at 1 ms resolution; use waveform alignment for finer estimates.
    if (scores[best] >= 0.70 && best > 0 && best < 2 * search_ms) {
        for (int i = 0; i < static_cast<int>(scores.size()); ++i) {
            if (std::abs(i - best) > 4 && scores[i] > scores[best] - 0.035) return false;
        }
        std::wprintf(L"WASAPI output offset: %+d ms (destination relative to source; match %.2f).\n",
                     best - search_ms, scores[best]);
        return true;
    }
    return false;
}

HRESULT read_observer(IAudioCaptureClient& capture, Envelope& envelope, double start_ms,
                      const WAVEFORMATEX& format) {
    for (;;) {
        BYTE* data = nullptr;
        UINT32 frames = 0;
        DWORD flags = 0;
        UINT64 timestamp = 0;
        HRESULT result = capture.GetBuffer(&data, &frames, &flags, nullptr, &timestamp);
        if (result == AUDCLNT_S_BUFFER_EMPTY) return S_OK;
        if (FAILED(result)) return result;
        envelope.add(data, frames, flags, timestamp, start_ms, format);
        result = capture.ReleaseBuffer(frames);
        if (FAILED(result)) return result;
    }
}

struct CaptureStamp {
    UINT64 first_frame;
    UINT64 qpc_100ns;
};

struct Playback {
    ComPtr<IAudioClient> stream;
    ComPtr<IAudioRenderClient> client;
    UINT32 capacity = 0;
    bool started = false;
    UINT64 submitted = 0;
    std::vector<CaptureStamp> capture_stamps;
    size_t stamp_index = 0;
    double ms_per_tick = 0;
    double ms_per_frame = 0;
    double min_ms = 0;
    double max_ms = 0;
    double sum_ms = 0;
    UINT64 timing_samples = 0;
    UINT64 invalid_timestamps = 0;

    void measure_submit() {
        while (stamp_index + 1 < capture_stamps.size() &&
               capture_stamps[stamp_index + 1].first_frame <= submitted) {
            ++stamp_index;
        }
        const auto& stamp = capture_stamps[stamp_index];
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        const double delay_ms = static_cast<double>(now.QuadPart) * ms_per_tick -
            static_cast<double>(stamp.qpc_100ns) / 10000.0 -
            static_cast<double>(submitted - stamp.first_frame) * ms_per_frame;
        if (stamp.qpc_100ns == 0 || delay_ms < 0) {
            ++invalid_timestamps;
            return;
        }
        if (timing_samples == 0 || delay_ms < min_ms) min_ms = delay_ms;
        if (timing_samples == 0 || delay_ms > max_ms) max_ms = delay_ms;
        sum_ms += delay_ms;
        ++timing_samples;
    }

    HRESULT open(IMMDevice& device, const WAVEFORMATEX& format, HANDLE ready) {
        HRESULT result = device.Activate(__uuidof(IAudioClient), CLSCTX_INPROC_SERVER, nullptr,
                                         reinterpret_cast<void**>(stream.GetAddressOf()));
        if (FAILED(result)) return result;
        result = stream->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_EVENTCALLBACK |
                                    AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY |
                                    AUDCLNT_STREAMFLAGS_NOPERSIST, 0, 0, &format, nullptr);
        if (FAILED(result)) return result;
        result = stream->SetEventHandle(ready);
        if (FAILED(result)) return result;
        result = stream->GetBufferSize(&capacity);
        if (FAILED(result)) return result;
        return stream->GetService(IID_PPV_ARGS(client.GetAddressOf()));
    }

    HRESULT submit(const BYTE* queue, UINT64 received, WORD frame_bytes, bool draining, bool& drained) {
        drained = false;
        const auto pending = received - submitted;
        if (!started && !draining && pending < capacity) return S_OK;

        UINT32 padding = 0;
        HRESULT result = stream->GetCurrentPadding(&padding);
        if (FAILED(result)) return result;
        if (padding > capacity) return E_UNEXPECTED;
        drained = pending == 0 && padding == 0;
        const auto frames = static_cast<UINT32>(std::min<UINT64>(pending, capacity - padding));
        if (frames == 0) return S_OK;

        BYTE* buffer = nullptr;
        result = client->GetBuffer(frames, &buffer);
        if (FAILED(result)) return result;
        std::memcpy(buffer, queue + submitted * frame_bytes, static_cast<size_t>(frames) * frame_bytes);
        result = client->ReleaseBuffer(frames, 0);
        if (FAILED(result)) return result;
        measure_submit();
        submitted += frames;

        if (!started) {
            result = stream->Start();
            started = SUCCEEDED(result);
        }
        return result;
    }
};

}

HRESULT capture_loopback(IMMDevice& output, IMMDevice* destination, bool measure) {
    const std::unique_ptr<void, decltype(&CloseHandle)> ready(
        CreateEventW(nullptr, FALSE, FALSE, nullptr), CloseHandle);
    if (!ready) return HRESULT_FROM_WIN32(GetLastError());

    ComPtr<IAudioClient> stream;
    ComPtr<IAudioCaptureClient> capture;
    MixFormat format(nullptr, CoTaskMemFree);
    HRESULT result = open_capture(output, ready.get(), stream, capture, format);
    if (FAILED(result)) return result;

    std::unique_ptr<void, decltype(&CloseHandle)> playback_ready(nullptr, CloseHandle);
    Playback playback;
    std::vector<BYTE> queue;
    if (destination) {
        playback_ready.reset(CreateEventW(nullptr, FALSE, FALSE, nullptr));
        if (!playback_ready) return HRESULT_FROM_WIN32(GetLastError());
        result = playback.open(*destination, *format, playback_ready.get());
        if (FAILED(result)) return result;

        // shortcut: retain a fixed window for the three-second demo; use a ring for continuous mirroring.
        UINT32 capture_capacity = 0;
        result = stream->GetBufferSize(&capture_capacity);
        if (FAILED(result)) return result;
        const auto max_frames = static_cast<UINT64>(format->nSamplesPerSec) * duration_ms / 1000 + capture_capacity;
        if (format->nBlockAlign == 0 || max_frames > queue.max_size() / format->nBlockAlign) return E_UNEXPECTED;
        if (format->nSamplesPerSec == 0 || max_frames > playback.capture_stamps.max_size()) return E_UNEXPECTED;
        LARGE_INTEGER frequency{};
        if (!QueryPerformanceFrequency(&frequency) || frequency.QuadPart <= 0) return E_FAIL;
        playback.ms_per_tick = 1000.0 / static_cast<double>(frequency.QuadPart);
        playback.ms_per_frame = 1000.0 / format->nSamplesPerSec;
        try {
            queue.resize(static_cast<size_t>(max_frames) * format->nBlockAlign);
            // A packet may contain just one frame. Reserve before starting audio I/O.
            playback.capture_stamps.reserve(static_cast<size_t>(max_frames));
        } catch (const std::bad_alloc&) {
            return E_OUTOFMEMORY;
        }
    }

    std::unique_ptr<void, decltype(&CloseHandle)> observer_ready(nullptr, CloseHandle);
    ComPtr<IAudioClient> observer_stream;
    ComPtr<IAudioCaptureClient> observer;
    MixFormat observer_format(nullptr, CoTaskMemFree);
    Envelope source_envelope, target_envelope;
    double measurement_start_ms = 0;
    if (measure) {
        if (!destination) return E_INVALIDARG;
        observer_ready.reset(CreateEventW(nullptr, FALSE, FALSE, nullptr));
        if (!observer_ready) return HRESULT_FROM_WIN32(GetLastError());
        result = open_capture(*destination, observer_ready.get(), observer_stream, observer, observer_format);
        if (FAILED(result)) return result;
        if (!is_float_mix(*format) || !is_float_mix(*observer_format)) {
            std::wprintf(L"Offset measurement requires a float32 WASAPI mix on both outputs.\n");
            return AUDCLNT_E_UNSUPPORTED_FORMAT;
        }
        LARGE_INTEGER start{};
        QueryPerformanceCounter(&start);
        measurement_start_ms = static_cast<double>(start.QuadPart) * playback.ms_per_tick;
        result = observer_stream->Start();
        if (FAILED(result)) return result;
    }

    result = stream->Start();
    if (FAILED(result)) return result;

    const ULONGLONG deadline = GetTickCount64() + duration_ms;
    const HANDLE events[] = {ready.get(), playback_ready.get(), observer_ready.get()};
    UINT64 total_frames = 0;
    UINT64 silent_frames = 0;
    UINT64 capture_discontinuities = 0;
    for (auto now = GetTickCount64(); now < deadline; now = GetTickCount64()) {
        BYTE* data = nullptr;
        UINT32 frames = 0;
        DWORD flags = 0;
        UINT64 captured_at = 0;
        result = capture->GetBuffer(&data, &frames, &flags, nullptr, destination ? &captured_at : nullptr);
        if (FAILED(result)) break;

        if (result == AUDCLNT_S_BUFFER_EMPTY) {
            if (destination) {
                bool drained = false;
                result = playback.submit(queue.data(), total_frames, format->nBlockAlign, false, drained);
                if (FAILED(result)) break;
            }
            if (measure) {
                result = read_observer(*observer.Get(), target_envelope, measurement_start_ms, *observer_format);
                if (FAILED(result)) break;
            }
            const DWORD wait = WaitForMultipleObjects(measure ? 3 : destination ? 2 : 1, events, FALSE,
                                                       static_cast<DWORD>(deadline - now));
            if (wait == WAIT_FAILED) result = HRESULT_FROM_WIN32(GetLastError());
            if (wait == WAIT_TIMEOUT || wait == WAIT_FAILED) break;
            continue;
        }

        if (destination) {
            if (total_frames + frames > queue.size() / format->nBlockAlign) {
                capture->ReleaseBuffer(frames);
                result = HRESULT_FROM_WIN32(ERROR_BUFFER_OVERFLOW);
                break;
            }
            if (flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY) ++capture_discontinuities;
            if (flags & AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR) captured_at = 0;
            playback.capture_stamps.push_back({total_frames, captured_at});
            if (measure) source_envelope.add(data, frames, flags, captured_at, measurement_start_ms, *format);
            BYTE* tail = queue.data() + total_frames * format->nBlockAlign;
            const auto bytes = static_cast<size_t>(frames) * format->nBlockAlign;
            if (flags & AUDCLNT_BUFFERFLAGS_SILENT) {
                std::memset(tail, format->wBitsPerSample == 8 ? 128 : 0, bytes);
            } else {
                std::memcpy(tail, data, bytes);
            }
        }
        total_frames += frames;
        if (flags & AUDCLNT_BUFFERFLAGS_SILENT) silent_frames += frames;
        result = capture->ReleaseBuffer(frames);
        if (FAILED(result)) break;
    }

    const HRESULT stop_result = stream->Stop();
    if (FAILED(result)) return result;
    if (FAILED(stop_result)) return stop_result;
    if (measure) {
        result = read_observer(*observer.Get(), target_envelope, measurement_start_ms, *observer_format);
        if (FAILED(result)) return result;
        result = observer_stream->Stop();
        if (FAILED(result)) return result;
    }

    if (destination && total_frames > 0) {
        const auto drain_deadline = GetTickCount64() + 1000;
        bool drained = false;
        while (!drained && GetTickCount64() < drain_deadline) {
            result = playback.submit(queue.data(), total_frames, format->nBlockAlign, true, drained);
            if (FAILED(result) || drained) break;
            if (WaitForSingleObject(playback_ready.get(), 10) == WAIT_FAILED) {
                result = HRESULT_FROM_WIN32(GetLastError());
                break;
            }
        }
        const HRESULT playback_stop = playback.started ? playback.stream->Stop() : S_OK;
        if (FAILED(result)) return result;
        if (FAILED(playback_stop)) return playback_stop;
        if (!drained) return HRESULT_FROM_WIN32(WAIT_TIMEOUT);
        std::wprintf(L"WASAPI playback: %llu frames sent to the second output.\n", playback.submitted);
    }

    if (destination) {
        if (playback.timing_samples > 0) {
            std::wprintf(L"Capture to playback queue: min %.2f ms, avg %.2f ms, max %.2f ms (%llu samples).\n",
                         playback.min_ms, playback.sum_ms / static_cast<double>(playback.timing_samples),
                         playback.max_ms, playback.timing_samples);
        } else {
            std::wprintf(L"Capture to playback queue: no valid timing samples.\n");
        }
        std::wprintf(L"Capture discontinuities: %llu. Invalid timing samples: %llu.\n",
                     capture_discontinuities, playback.invalid_timestamps);
    }

    std::wprintf(L"WASAPI loopback (%lu ms): %llu frames, %llu flagged as silent. %lu Hz, %u channels.\n",
                 duration_ms, total_frames, silent_frames, format->nSamplesPerSec, format->nChannels);
    if (total_frames == 0) {
        std::wprintf(L"No frames received. Play audio on the selected output and try again.\n");
    }
    if (measure && !report_offset(source_envelope, target_envelope)) {
        std::wprintf(L"WASAPI output offset: no reliable match. Try distinct clicks with the destination otherwise silent.\n");
        return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }
    return S_OK;
}
