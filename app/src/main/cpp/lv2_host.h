// LV2 host interface — lilv scan / instantiate / run.
// Primary model (plan §2.1): in-process LV2, GuitarRackCraft model.
// This file is the interface + the graceful fallback. The real lilv
// implementation is compiled only when MYGUITAR_WITH_LILV is ON and
// lilv/serd/sord are vendored (third_party/README.md). Without it the
// host reports "no plugins available" and the engine stays dry — it
// never pretends a plugin is loaded.
#pragma once

#include <string>
#include <vector>

namespace myguitar {

struct Lv2PluginInfo {
    std::string uri;        // e.g. http://guitarix.sourceforge.net/plugins/gx_BlueAmp#...
    std::string name;       // e.g. "GxBlueAmp"
    std::string bundlePath; // e.g. <files>/plugins/GxBlueAmp.lv2
    std::string role;       // drive | amp | cab | utility
    bool available = false;
};

// One loaded plugin instance. The audio thread calls process() only.
class Lv2Plugin {
public:
    virtual ~Lv2Plugin() = default;
    virtual void process(float* data, int n) = 0;
    virtual void setParam(const std::string& symbol, float value) = 0;
    virtual float getParam(const std::string& symbol) const = 0;
    virtual std::string name() const = 0;
    virtual bool isLoaded() const = 0;
};

// Host: scans bundle dirs, lists plugins, instantiates by URI.
// Implementations must do all file I/O / scanning OFF the audio thread.
class Lv2Host {
public:
    virtual ~Lv2Host() = default;
    // Scan pluginDirs (each containing *.lv2 bundles). Returns plugins found.
    virtual std::vector<Lv2PluginInfo> scan(
        const std::vector<std::string>& pluginDirs) = 0;
    // Instantiate a plugin for the audio thread. Returns nullptr on failure.
    virtual Lv2Plugin* instantiate(const std::string& uri, int sampleRate) = 0;
    virtual std::string lastError() const = 0;
    virtual bool lilvLinked() const = 0;
};

// Factory: returns the lilv host when linked, else the stub host.
Lv2Host* createLv2Host();

}  // namespace myguitar
