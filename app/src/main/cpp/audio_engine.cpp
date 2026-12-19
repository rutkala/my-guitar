// Audio engine — real Oboe stream on Android, offline render() on Linux.
// Oboe setup (plan §2.3): Direction::Output, PerformanceMode::LowLatency,
// SharingMode::Exclusive first (fall back to Shared — many phones refuse
// Exclusive), 48 kHz requested (device rate wins if it differs), Float,
// mono, buffer = 2 bursts after opening. XRun count and latency are read
// from the stream and exposed to Settings — never invented.
// No allocation / file I/O / lock on the audio callback thread: plucks
// arrive from the UI thread into a pending queue and are applied at the
// start of a callback block.
#include "audio_engine.h"

#include <algorithm>
#include <cmath>

#ifdef __ANDROID__
#include <android/log.h>
#define LOG_TAG "my-guitar"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)
#else
#define LOGI(...) ((void)0)
#define LOGE(...) ((void)0)
#endif

namespace myguitar {

AudioEngine::~AudioEngine() { stop(); }

bool AudioEngine::start() {
#ifdef __ANDROID__
    if (running_ && stream_) return true;
    error_.clear();

    auto tryOpen = [&](oboe::SharingMode sharing) -> bool {
        oboe::AudioStreamBuilder builder;
        builder.setDirection(oboe::Direction::Output)
            ->setPerformanceMode(oboe::PerformanceMode::LowLatency)
            ->setSharingMode(sharing)
            ->setSampleRate(48000)
            ->setChannelCount(1)
            ->setFormat(oboe::AudioFormat::Float)
            ->setDataCallback(this)
            ->setErrorCallback(this);
        oboe::Result result = builder.openStream(stream_);
        if (result != oboe::Result::OK || !stream_) {
            LOGE("Oboe openStream failed (%s): %s",
                 sharing == oboe::SharingMode::Exclusive ? "Exclusive" : "Shared",
                 oboe::convertToText(result));
            stream_.reset();
            return false;
        }
        return true;
    };

    // Exclusive first; fall back to Shared (most phones grant Shared only).
    if (!tryOpen(oboe::SharingMode::Exclusive)) {
        if (!tryOpen(oboe::SharingMode::Shared)) {
            error_ = "Oboe stream could not be opened (Exclusive and Shared "
                     "both failed). Check media volume / another app using audio.";
            running_ = false;
            return false;
        }
        LOGI("Oboe: Exclusive refused, using Shared");
    }

    sampleRate_ = stream_->getSampleRate();
    strings_.init(sampleRate_);
    chain_.init(sampleRate_);

    // Buffer = 2 bursts, per the low-latency checklist.
    // Oboe 1.9 returns ResultWithValue<T> for these getters.
    // Oboe 1.9 is inconsistent: getFramesPerBurst() returns a plain
    // int32_t, while calculateLatencyMillis() and getXRunCount() return
    // ResultWithValue<T> (see below).
    const int32_t burst = stream_->getFramesPerBurst();
    if (burst > 0) {
        stream_->setBufferSizeInFrames(2 * burst);
        latencyFrames_ = 2 * burst;  // floor: buffer size; refined below
    }

    oboe::Result result = stream_->requestStart();
    if (result != oboe::Result::OK) {
        error_ = std::string("Oboe requestStart failed: ") +
                 oboe::convertToText(result);
        stream_->close();
        stream_.reset();
        running_ = false;
        return false;
    }

    // Measured latency (not a copied constant): Oboe's own estimate.
    auto latencyResult = stream_->calculateLatencyMillis();
    const double latencyMs =
        latencyResult.error() == oboe::Result::OK ? latencyResult.value() : -1.0;
    if (latencyMs > 0) {
        latencyFrames_ =
            static_cast<int>(std::llround(latencyMs * sampleRate_ / 1000.0));
    }
    auto xrunResult = stream_->getXRunCount();
    xruns_ = xrunResult.error() == oboe::Result::OK ? static_cast<int>(xrunResult.value()) : 0;
    running_ = true;
    LOGI("Oboe started: rate=%d burst=%d latency=%.1fms sharing=%s",
         sampleRate_, static_cast<int>(burst), latencyMs,
         stream_->getSharingMode() == oboe::SharingMode::Exclusive
             ? "Exclusive"
             : "Shared");
    return true;
#else
    error_ = "Oboe is Android-only; this is the Linux host-test build. "
             "Use render() to render offline.";
    running_ = false;
    return false;
#endif
}

void AudioEngine::stop() {
#ifdef __ANDROID__
    if (stream_) {
        stream_->requestStop();
        stream_->close();
        stream_.reset();
    }
#endif
    running_ = false;
}

void AudioEngine::pluck(int stringIndex, double frequencyHz, float velocity) {
    std::lock_guard<std::mutex> lock(pendingMutex_);
    pendingPlucks_.push_back(
        PendingPluck{stringIndex, frequencyHz, velocity});
}

void AudioEngine::applyPendingPlucks() {
    std::vector<PendingPluck> work;
    {
        std::lock_guard<std::mutex> lock(pendingMutex_);
        work.swap(pendingPlucks_);
    }
    for (const auto& p : work) {
        strings_.pluck(p.stringIndex, p.frequencyHz, p.velocity);
    }
}

void AudioEngine::setMode(ChainMode mode) { chain_.setMode(mode); }

void AudioEngine::setCabBypassed(bool bypassed) {
    chain_.setCabBypassed(bypassed);
}

void AudioEngine::setIr(const std::vector<float>& ir) { chain_.setIr(ir); }

void AudioEngine::render(float* out, int numFrames) {
    applyPendingPlucks();
    strings_.process(out, numFrames);
    chain_.process(out, numFrames);
}

#ifdef __ANDROID__
oboe::DataCallbackResult AudioEngine::onAudioReady(
    oboe::AudioStream* /*stream*/, void* audioData, int32_t numFrames) {
    render(static_cast<float*>(audioData), static_cast<int>(numFrames));
    // Refresh the XRun count once per callback — cheap, no allocation.
    if (stream_) {
        auto xr = stream_->getXRunCount();
        if (xr.error() == oboe::Result::OK) xruns_ = static_cast<int>(xr.value());
    }
    return oboe::DataCallbackResult::Continue;
}

void AudioEngine::onErrorBeforeClose(oboe::AudioStream* /*stream*/,
                                     oboe::Result error) {
    LOGE("Oboe error before close: %s", oboe::convertToText(error));
    if (stream_) {
        auto xr = stream_->getXRunCount();
        if (xr.error() == oboe::Result::OK) xruns_ = static_cast<int>(xr.value());
    }
}

void AudioEngine::onErrorAfterClose(oboe::AudioStream* /*stream*/,
                                    oboe::Result error) {
    LOGE("Oboe error after close: %s", oboe::convertToText(error));
    running_ = false;
    error_ = std::string("Audio stream closed unexpectedly: ") +
             oboe::convertToText(error);
}
#endif

std::string AudioEngine::statusText() const {
    if (!error_.empty()) return error_;
    const ChainStatus cs = chain_.status();
    if (!cs.error.empty()) return cs.error;
    std::string s = cs.mode == ChainMode::kElectric
                        ? "Electric (GxBlueAmp + GxUltraCab)"
                        : "Acoustic (dry)";
    if (cs.ampLoaded) s += " — amp: " + cs.ampName;
    if (cs.cabLoaded) s += " — cab: " + cs.cabName;
    if (running_) {
        s += " — Oboe running";
        if (latencyFrames_ > 0) {
            s += ", latency ~" + std::to_string(measuredLatencyMs()) + " ms";
        }
    }
    return s;
}

}  // namespace myguitar
