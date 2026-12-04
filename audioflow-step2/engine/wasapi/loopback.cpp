#include "loopback.h"

#include <audioclient.h>
#include <wrl/client.h>

#include <cwchar>
#include <memory>

using Microsoft::WRL::ComPtr;

HRESULT capture_loopback(IMMDevice& output) {
    const std::unique_ptr<void, decltype(&CloseHandle)> ready(
        CreateEventW(nullptr, FALSE, FALSE, nullptr), CloseHandle);
    if (!ready) return HRESULT_FROM_WIN32(GetLastError());

    ComPtr<IAudioClient> stream;
    HRESULT result = output.Activate(__uuidof(IAudioClient), CLSCTX_INPROC_SERVER, nullptr,
                                     reinterpret_cast<void**>(stream.GetAddressOf()));
    if (FAILED(result)) return result;

    WAVEFORMATEX* raw_format = nullptr;
    result = stream->GetMixFormat(&raw_format);
    if (FAILED(result)) return result;
    const std::unique_ptr<WAVEFORMATEX, decltype(&CoTaskMemFree)> format(raw_format, CoTaskMemFree);

    result = stream->Initialize(AUDCLNT_SHAREMODE_SHARED,
                                AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK,
                                0, 0, format.get(), nullptr);
    if (FAILED(result)) return result;
    result = stream->SetEventHandle(ready.get());
    if (FAILED(result)) return result;

    ComPtr<IAudioCaptureClient> capture;
    result = stream->GetService(IID_PPV_ARGS(capture.GetAddressOf()));
    if (FAILED(result)) return result;
    result = stream->Start();
    if (FAILED(result)) return result;

    constexpr DWORD duration_ms = 3000;
    const ULONGLONG deadline = GetTickCount64() + duration_ms;
    UINT64 total_frames = 0;
    UINT64 silent_frames = 0;
    for (auto now = GetTickCount64(); now < deadline; now = GetTickCount64()) {
        BYTE* data = nullptr;
        UINT32 frames = 0;
        DWORD flags = 0;
        result = capture->GetBuffer(&data, &frames, &flags, nullptr, nullptr);
        if (FAILED(result)) break;

        if (result == AUDCLNT_S_BUFFER_EMPTY) {
            const DWORD wait = WaitForSingleObject(ready.get(), static_cast<DWORD>(deadline - now));
            if (wait == WAIT_FAILED) result = HRESULT_FROM_WIN32(GetLastError());
            if (wait != WAIT_OBJECT_0) break;
            continue;
        }

        total_frames += frames;
        if (flags & AUDCLNT_BUFFERFLAGS_SILENT) silent_frames += frames;
        result = capture->ReleaseBuffer(frames);
        if (FAILED(result)) break;
    }

    const HRESULT stop_result = stream->Stop();
    if (FAILED(result)) return result;
    if (FAILED(stop_result)) return stop_result;

    std::wprintf(L"WASAPI loopback (%lu ms): %llu frames, %llu flagged as silent. %lu Hz, %u channels.\n",
                 duration_ms, total_frames, silent_frames, format->nSamplesPerSec, format->nChannels);
    if (total_frames == 0) {
        std::wprintf(L"No frames received. Play audio on the selected output and try again.\n");
    }
    return S_OK;
}
