#include "engine/wasapi/loopback.cpp"

#include <cassert>

int main() {
    WAVEFORMATEX format{};
    format.nSamplesPerSec = 48000;
    format.nChannels = 1;
    format.nBlockAlign = sizeof(float);
    Envelope source, delayed, silence;
    std::array<float, 48> frames;
    constexpr int delay = 37;
    for (int ms = 0; ms < 2900; ++ms) {
        const bool pulse = (ms >= 419 && ms < 426) || (ms >= 740 && ms < 756) ||
                           (ms >= 1519 && ms < 1531) || (ms >= 2165 && ms < 2189);
        frames.fill(pulse ? 0.5f : 0.0f);
        const auto now = static_cast<UINT64>(1000 + ms) * 10000;
        const auto* data = reinterpret_cast<const BYTE*>(frames.data());
        source.add(data, 48, 0, now, 1000, format);
        delayed.add(data, 48, 0, now + delay * 10000, 1000, format);
        silence.add(nullptr, 48, AUDCLNT_BUFFERFLAGS_SILENT, now, 1000, format);
    }
    assert(match_score(source, delayed, delay) > 0.99);
    assert(match_score(delayed, source, -delay) > 0.99);
    assert(match_score(source, delayed, 0) < 0.6);
    assert(report_offset(source, delayed));
    assert(report_offset(delayed, source));
    assert(!report_offset(source, silence));
}
