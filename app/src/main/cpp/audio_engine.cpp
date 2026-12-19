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

AudioEngine::~AudioEngine() {
    stop();
    chain_.setAmp(nullptr);
    chain_.setCab(nullptr);
    ampPlugin_.reset();
    cabPlugin_.reset();
}

void AudioEngine::setError(const std::string& msg) {
    std::lock_guard<std::mutex> lock(errorMutex_);
    error_ = msg;
}

std::string AudioEngine::getError() const {
    std::lock_guard<std::mutex> lock(errorMutex_);
    return error_;
}

bool AudioEngine::instantiatePluginsForRate(int sampleRate) {
    chain_.setAmp(nullptr);
    chain_.setCab(nullptr);
    ampPlugin_.reset();
    cabPlugin_.reset();
    loadedPluginRate_ = sampleRate;

    if (pluginDir_.empty()) {
        chain_.setLoadError("plugin directory not configured");
        return false;
    }

    setLv2PluginDirs({pluginDir_});
    lv2Host_ = createLv2Host();
    if (!lv2Host_) {
        chain_.setLoadError("createLv2Host() returned null");
        return false;
    }

    lv2Host_->scan({pluginDir_});

    // Instantiate GxBlueAmp; TTL default for BYPASS is 1, so force BYPASS=0.
    // All other controls remain at their TTL defaults.
    ampPlugin_.reset(lv2Host_->instantiate(kGxBlueAmpUri, sampleRate));
    if (ampPlugin_) {
        const bool hasBypass = ampPlugin_->hasParam("BYPASS");
        if (hasBypass) ampPlugin_->setParam("BYPASS", 0.0f);
        chain_.setAmp(ampPlugin_.get());
        LOGI("Loaded amp: %s (BYPASS port %s)", ampPlugin_->name().c_str(),
             hasBypass ? "set to 0" : "not found");
    } else {
        LOGE("Failed to load GxBlueAmp (%s): %s", kGxBlueAmpUri,
             lv2Host_->lastError().c_str());
    }

    // Instantiate GxUltraCab (2 in / 2 out stereo handled inside LilvPluginImpl);
    // force BYPASS=0 and leave all other controls at TTL defaults.
    cabPlugin_.reset(lv2Host_->instantiate(kGxUltraCabUri, sampleRate));
    if (cabPlugin_) {
        const bool hasBypass = cabPlugin_->hasParam("BYPASS");
        if (hasBypass) cabPlugin_->setParam("BYPASS", 0.0f);
        chain_.setCab(cabPlugin_.get());
        LOGI("Loaded cab: %s (BYPASS port %s)", cabPlugin_->name().c_str(),
             hasBypass ? "set to 0" : "not found");
    } else {
        LOGE("Failed to load GxUltraCab (%s): %s", kGxUltraCabUri,
             lv2Host_->lastError().c_str());
    }

    if (ampPlugin_ && cabPlugin_) {
        chain_.setLoadError("");
        return true;
    }
    chain_.setLoadError(lv2Host_->lastError());
    return false;
}

bool AudioEngine::loadPlugins(const std::string& pluginDir) {
    if (running_.load(std::memory_order_acquire)) {
        LOGE("loadPlugins() called while stream is running; stop first");
        return false;
    }
    pluginDir_ = pluginDir;
    return instantiatePluginsForRate(sampleRate_.load(std::memory_order_acquire));
}

bool AudioEngine::start() {
#ifdef __ANDROID__
    if (running_.load(std::memory_order_acquire) && stream_) return true;
    setError("");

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
            setError("Oboe stream could not be opened (Exclusive and Shared "
                     "both failed). Check media volume / another app using audio.");
            running_.store(false, std::memory_order_release);
            return false;
        }
        LOGI("Oboe: Exclusive refused, using Shared");
    }

    const int realRate = stream_->getSampleRate();
    sampleRate_.store(realRate, std::memory_order_release);
    strings_.init(realRate);
    chain_.init(realRate);

    // If the device runs at a different rate than when plugins were loaded,
    // re-instantiate them at the real stream rate before starting audio.
    if (!pluginDir_.empty() && loadedPluginRate_ != realRate) {
        instantiatePluginsForRate(realRate);
    }

    // Buffer = 2 bursts, per the low-latency checklist.
    // Oboe 1.9 is inconsistent: getFramesPerBurst() returns a plain
    // int32_t, while calculateLatencyMillis() and getXRunCount() return
    // ResultWithValue<T> (see below).
    const int32_t burst = stream_->getFramesPerBurst();
    if (burst > 0) {
        stream_->setBufferSizeInFrames(2 * burst);
        latencyFrames_.store(2 * burst, std::memory_order_release);  // floor
    }

    oboe::Result result = stream_->requestStart();
    if (result != oboe::Result::OK) {
        setError(std::string("Oboe requestStart failed: ") +
                 oboe::convertToText(result));
        stream_->close();
        stream_.reset();
        running_.store(false, std::memory_order_release);
        return false;
    }

    // Measured latency (not a copied constant): Oboe's own estimate.
    auto latencyResult = stream_->calculateLatencyMillis();
    const double latencyMs =
        latencyResult.error() == oboe::Result::OK ? latencyResult.value() : -1.0;
    if (latencyMs > 0) {
        latencyFrames_.store(
            static_cast<int>(std::llround(latencyMs * realRate / 1000.0)),
            std::memory_order_release);
    }
    auto xrunResult = stream_->getXRunCount();
    xruns_.store(xrunResult.error() == oboe::Result::OK
                     ? static_cast<int>(xrunResult.value())
                     : 0,
                 std::memory_order_release);
    running_.store(true, std::memory_order_release);
    LOGI("Oboe started: rate=%d burst=%d latency=%.1fms sharing=%s",
         realRate, static_cast<int>(burst), latencyMs,
         stream_->getSharingMode() == oboe::SharingMode::Exclusive
             ? "Exclusive"
             : "Shared");
    return true;
#else
    setError("Oboe is Android-only; this is the Linux host-test build. "
             "Use render() to render offline.");
    running_.store(false, std::memory_order_release);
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
    running_.store(false, std::memory_order_release);
}

void AudioEngine::pluck(int stringIndex, double frequencyHz, float velocity) {
    // Lock-free SPSC push (drops oldest? no — drops new if 64 plucks pending).
    const float capped =
        std::clamp(velocity, 0.0f, PluckedString::kMaxPluckVelocity);
    const std::size_t write = pluckWrite_.load(std::memory_order_relaxed);
    const std::size_t next = (write + 1) & (kPluckQueueCapacity - 1);
    if (next == pluckRead_.load(std::memory_order_acquire)) {
        return;  // Queue full; never block or allocate.
    }
    pluckQueue_[write] = PendingPluck{stringIndex, frequencyHz, capped};
    pluckWrite_.store(next, std::memory_order_release);
}

void AudioEngine::applyPendingPlucks() {
    // Audio-thread side: lock-free, zero allocation.
    std::size_t read = pluckRead_.load(std::memory_order_relaxed);
    const std::size_t write = pluckWrite_.load(std::memory_order_acquire);
    while (read != write) {
        const PendingPluck p = pluckQueue_[read];
        strings_.pluck(p.stringIndex, p.frequencyHz, p.velocity);
        read = (read + 1) & (kPluckQueueCapacity - 1);
    }
    pluckRead_.store(read, std::memory_order_release);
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
    oboe::AudioStream* stream, void* audioData, int32_t numFrames) {
    render(static_cast<float*>(audioData), static_cast<int>(numFrames));
    // Use callback's raw stream pointer (avoid touching shared_ptr stream_
    // on the real-time thread). Refresh XRun count atomically.
    if (stream != nullptr) {
        auto xr = stream->getXRunCount();
        if (xr.error() == oboe::Result::OK) {
            xruns_.store(static_cast<int>(xr.value()), std::memory_order_release);
        }
    }
    return oboe::DataCallbackResult::Continue;
}

void AudioEngine::onErrorBeforeClose(oboe::AudioStream* stream,
                                     oboe::Result error) {
    LOGE("Oboe error before close: %s", oboe::convertToText(error));
    if (stream != nullptr) {
        auto xr = stream->getXRunCount();
        if (xr.error() == oboe::Result::OK) {
            xruns_.store(static_cast<int>(xr.value()), std::memory_order_release);
        }
    }
}

void AudioEngine::onErrorAfterClose(oboe::AudioStream* /*stream*/,
                                    oboe::Result error) {
    LOGE("Oboe error after close: %s", oboe::convertToText(error));
    running_.store(false, std::memory_order_release);
    setError(std::string("Audio stream closed unexpectedly: ") +
             oboe::convertToText(error));
}
#endif

std::string AudioEngine::statusText() const {
    const std::string err = getError();
    if (!err.empty()) return err;
    const ChainStatus cs = chain_.status();
    std::string s;
    if (cs.mode == ChainMode::kElectric) {
        s = "Electric";
        if (cs.ampLoaded) s += " — amp: " + cs.ampName;
        if (cs.cabLoaded) s += " — cab: " + cs.cabName;
        if (!cs.error.empty()) s += " — " + cs.error;
    } else {
        s = "Acoustic (dry)";
    }
    if (running_.load(std::memory_order_acquire)) {
        s += " — Oboe running";
        const int ms = measuredLatencyMs();
        if (ms > 0) {
            s += ", latency ~" + std::to_string(ms) + " ms";
        }
    }
    return s;
}

}  // namespace myguitar
