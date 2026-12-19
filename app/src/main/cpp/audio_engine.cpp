// Audio engine — see audio_engine.h. Oboe code is in the
// #ifdef __ANDROID__ section; the Linux host-test build uses render()
// directly, with no Oboe dependency, so the DSP core is testable here.
#include "audio_engine.h"

#ifdef __ANDROID__
#include <oboe/Oboe.h>
#endif

namespace myguitar {

AudioEngine::~AudioEngine() { stop(); }

bool AudioEngine::start() {
#ifdef __ANDROID__
    // Real Oboe stream setup lives here on Android:
    //   oboe::AudioStreamBuilder builder;
    //   builder.setDirection(oboe::Direction::Output)
    //       ->setPerformanceMode(oboe::PerformanceMode::LowLatency)
    //       ->setSharingMode(oboe::SharingMode::Exclusive) // fall back to Shared
    //       ->setSampleRate(48000)
    //       ->setChannelCount(1)
    //       ->setFormat(oboe::AudioFormat::Float)
    //       ->setDataCallback(... render() ...)
    //       ->setErrorCallback(... xruns_++ on disconnect ...);
    //   stream->requestStart();
    //   stream->setBufferSizeInFrames(2 * stream->getFramesPerBurst());
    //   latencyFrames_ = measured via stream->getTimestamp... (not a constant).
    // This body is intentionally left as the commented spec in this slice:
    // the Oboe builder code must be written against the real Prefab Oboe
    // headers on a dev machine and compiled there, not faked here.
    // Until then, start() reports "not built for Android yet".
    error_ = "Oboe stream not built yet — build on a dev machine with the "
             "Android NDK (see README.md). Dry DSP core is testable via "
             "native/host-test.";
    running_ = false;
    return false;
#else
    error_ = "Oboe is Android-only; this is the Linux host-test build. "
             "Use render() to render offline.";
    running_ = false;
    return false;
#endif
}

void AudioEngine::stop() { running_ = false; }

void AudioEngine::pluck(int stringIndex, double frequencyHz, float velocity) {
    strings_.pluck(stringIndex, frequencyHz, velocity);
}

void AudioEngine::setMode(ChainMode mode) { chain_.setMode(mode); }

void AudioEngine::setIr(const std::vector<float>& ir) { chain_.setIr(ir); }

void AudioEngine::render(float* out, int numFrames) {
    strings_.process(out, numFrames);
    chain_.process(out, numFrames);
}

std::string AudioEngine::statusText() const {
    if (!error_.empty()) return error_;
    const ChainStatus cs = chain_.status();
    if (!cs.error.empty()) return cs.error;
    return cs.mode == ChainMode::kElectric ? "Electric (LV2 chain)"
                                           : "Acoustic (dry)";
}

}  // namespace myguitar
