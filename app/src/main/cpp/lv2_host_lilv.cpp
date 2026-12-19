// Real lilv LV2 host — compiled only when MYGUITAR_WITH_LILV=ON and
// lilv/serd/sord/sratom/zix are vendored (scripts/fetch_deps.sh +
// scripts/build_plugins_arm64.sh). See lv2_host.h for the interface.
//
// Rules: all scanning / instantiation happens OFF the audio thread.
// process() does no allocation, no file I/O, no locking — it just runs
// the instantiated plugin on the pre-allocated scratch buffers.
// Control ports are set from their TTL defaults at instantiate time;
// AudioEngine sets BYPASS=0 on GxBlueAmp / GxUltraCab after instantiate.
// GxUltraCab is STEREO (2 inputs / 2 outputs): the host feeds the same
// mono signal to both inputs and mixes both outputs (average) back
// to mono, so a mono guitar chain works with a stereo cab.
// GxUltraCab takes NO IR file (Faust filter cab sim) — do not pass one.
#ifdef MYGUITAR_WITH_LILV

#include <dirent.h>
#include <sys/stat.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <lilv/lilv.h>

#include "lv2_host.h"

namespace myguitar {
namespace {

constexpr const char* kLv2CoreAudioPort =
    "http://lv2plug.in/ns/lv2core#AudioPort";
constexpr const char* kLv2CoreControlPort =
    "http://lv2plug.in/ns/lv2core#ControlPort";
constexpr const char* kLv2CoreInputPort =
    "http://lv2plug.in/ns/lv2core#InputPort";

constexpr std::size_t kMaxScratchFrames = 8192;

std::mutex g_dirsMutex;
std::vector<std::string> g_pluginDirs;

bool endsWith(const std::string& s, const std::string& suffix) {
    return s.size() >= suffix.size() &&
           s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

class LilvPluginImpl final : public Lv2Plugin {
public:
    LilvPluginImpl(LilvInstance* instance, std::string name,
                   std::vector<float> controlValues,
                   std::vector<uint32_t> audioInPorts,
                   std::vector<uint32_t> audioOutPorts,
                   std::map<std::string, uint32_t> paramIndex)
        : instance_(instance),
          name_(std::move(name)),
          controls_(std::move(controlValues)),
          audioIn_(std::move(audioInPorts)),
          audioOut_(std::move(audioOutPorts)),
          paramIndex_(std::move(paramIndex)),
          inScratch_(kMaxScratchFrames, 0.0f),
          outScratch_(kMaxScratchFrames, 0.0f) {
        // Connect control ports once (off the audio thread).
        for (const auto& kv : paramIndex_) {
            lilv_instance_connect_port(instance_, kv.second,
                                       &controls_[kv.second]);
        }
    }

    ~LilvPluginImpl() override {
        if (instance_) {
            lilv_instance_deactivate(instance_);
            lilv_instance_free(instance_);
        }
    }

    void process(float* data, int n) override {
        if (!instance_ || !data || n <= 0 || audioOut_.empty()) return;
        // Process in chunks bounded by pre-allocated scratch buffers so
        // process() never allocates. Feeding mono via inScratch_ avoids
        // aliasing when a stereo plugin writes out0 before reading in1
        // or when a mono plugin is not safe for in-place processing.
        int done = 0;
        while (done < n) {
            const int chunk = std::min<int>(
                n - done, static_cast<int>(kMaxScratchFrames));
            std::memcpy(inScratch_.data(), data + done,
                        static_cast<std::size_t>(chunk) * sizeof(float));
            // Feed the same mono signal to all audio input ports.
            for (uint32_t p : audioIn_) {
                lilv_instance_connect_port(instance_, p, inScratch_.data());
            }
            // Route out0 -> caller buffer, additional outputs -> outScratch_.
            for (std::size_t i = 0; i < audioOut_.size(); ++i) {
                lilv_instance_connect_port(
                    instance_, audioOut_[i],
                    i == 0 ? (data + done) : outScratch_.data());
            }
            lilv_instance_run(instance_, static_cast<uint32_t>(chunk));
            if (audioOut_.size() >= 2) {
                // Mix stereo (or dual-output) back to mono.
                for (int i = 0; i < chunk; ++i) {
                    data[done + i] =
                        0.5f * (data[done + i] + outScratch_[static_cast<std::size_t>(i)]);
                }
            }
            done += chunk;
        }
    }

    void setParam(const std::string& symbol, float value) override {
        auto it = paramIndex_.find(symbol);
        if (it != paramIndex_.end() && it->second < controls_.size()) {
            controls_[it->second] = value;
        }
    }

    float getParam(const std::string& symbol) const override {
        auto it = paramIndex_.find(symbol);
        if (it != paramIndex_.end() && it->second < controls_.size()) {
            return controls_[it->second];
        }
        return 0.0f;
    }

    bool hasParam(const std::string& symbol) const override {
        return paramIndex_.find(symbol) != paramIndex_.end();
    }

    std::string name() const override { return name_; }
    bool isLoaded() const override { return instance_ != nullptr; }

private:
    LilvInstance* instance_ = nullptr;
    std::string name_;
    std::vector<float> controls_;  // indexed by port index
    std::vector<uint32_t> audioIn_;
    std::vector<uint32_t> audioOut_;
    std::map<std::string, uint32_t> paramIndex_;  // symbol -> port index
    std::vector<float> inScratch_;
    std::vector<float> outScratch_;
};

class LilvHostImpl final : public Lv2Host {
public:
    LilvHostImpl() {
        world_ = lilv_world_new();
        if (world_) {
            lilv_world_load_specifications(world_);
            lilv_world_load_plugin_classes(world_);
        }
    }

    ~LilvHostImpl() override {
        if (world_) lilv_world_free(world_);
    }

    std::vector<Lv2PluginInfo> scan(
        const std::vector<std::string>& pluginDirs) override {
        std::vector<Lv2PluginInfo> out;
        if (!world_) {
            lastError_ = "lilv_world_new() failed";
            return out;
        }
        lastError_.clear();

        std::vector<std::string> dirs = pluginDirs;
        if (dirs.empty()) {
            std::lock_guard<std::mutex> lock(g_dirsMutex);
            dirs = g_pluginDirs;
        }

        int bundlesLoaded = 0;
        for (const auto& dir : dirs) {
            bundlesLoaded += loadBundlesInDir(dir);
        }

        const LilvPlugins* plugins = lilv_world_get_all_plugins(world_);
        if (plugins) {
            LILV_FOREACH(plugins, it, plugins) {
                const LilvPlugin* plugin = lilv_plugins_get(plugins, it);
                if (!plugin) continue;
                Lv2PluginInfo info;
                // lilv_plugin_get_uri returns a borrowed const node — do NOT free.
                const LilvNode* uri = lilv_plugin_get_uri(plugin);
                info.uri = uri ? lilv_node_as_string(uri) : "";
                // lilv_plugin_get_name returns an owned node — MUST free.
                LilvNode* name = lilv_plugin_get_name(plugin);
                info.name = name ? lilv_node_as_string(name) : info.uri;
                if (name) lilv_node_free(name);
                // lilv_plugin_get_bundle_uri returns a borrowed const node — do NOT free.
                const LilvNode* bundleUri = lilv_plugin_get_bundle_uri(plugin);
                if (bundleUri) {
                    const char* str = lilv_node_as_string(bundleUri);
                    if (str) info.bundlePath = str;
                }
                info.available = true;
                info.role = "utility";
                if (info.name.find("Amp") != std::string::npos ||
                    info.name.find("Plexi") != std::string::npos) {
                    info.role = "amp";
                } else if (info.name.find("Cab") != std::string::npos) {
                    info.role = "cab";
                }
                out.push_back(std::move(info));
            }
        }
        if (out.empty()) {
            lastError_ = "no LV2 plugins found";
            if (bundlesLoaded == 0 && !dirs.empty()) {
                lastError_ += " in " + dirs.front();
            }
        }
        return out;
    }

    Lv2Plugin* instantiate(const std::string& uri, int sampleRate) override {
        if (!world_) {
            lastError_ = "lilv world not initialized";
            return nullptr;
        }
        const LilvPlugins* plugins = lilv_world_get_all_plugins(world_);
        const LilvPlugin* plugin = nullptr;
        if (plugins) {
            LILV_FOREACH(plugins, it, plugins) {
                const LilvPlugin* p = lilv_plugins_get(plugins, it);
                if (!p) continue;
                const LilvNode* u = lilv_plugin_get_uri(p);
                if (u && uri == lilv_node_as_string(u)) {
                    plugin = p;
                    break;
                }
            }
        }
        if (!plugin) {
            lastError_ = "LV2 plugin not found: " + uri;
            return nullptr;
        }
        LilvInstance* instance = lilv_plugin_instantiate(
            plugin, static_cast<double>(sampleRate), nullptr);
        if (!instance) {
            lastError_ = "LV2 instantiate failed: " + uri;
            return nullptr;
        }

        const uint32_t numPorts = lilv_plugin_get_num_ports(plugin);
        std::vector<float> controls(numPorts, 0.0f);
        std::vector<uint32_t> audioIn, audioOut;
        std::map<std::string, uint32_t> paramIndex;
        LilvNode* audioClass = lilv_new_uri(world_, kLv2CoreAudioPort);
        LilvNode* controlClass = lilv_new_uri(world_, kLv2CoreControlPort);
        LilvNode* inputClass = lilv_new_uri(world_, kLv2CoreInputPort);
        for (uint32_t i = 0; i < numPorts; ++i) {
            const LilvPort* port = lilv_plugin_get_port_by_index(plugin, i);
            const bool isAudio = lilv_port_is_a(plugin, port, audioClass);
            const bool isControl = lilv_port_is_a(plugin, port, controlClass);
            const bool isInput = lilv_port_is_a(plugin, port, inputClass);
            if (isAudio) {
                (isInput ? audioIn : audioOut).push_back(i);
            } else if (isControl) {
                // Start all controls at TTL defaults. Caller overrides
                // BYPASS=0 on GxBlueAmp / GxUltraCab after instantiate.
                LilvNode* def = nullptr;
                LilvNode* min = nullptr;
                LilvNode* max = nullptr;
                lilv_port_get_range(plugin, port, &def, &min, &max);
                controls[i] = def ? lilv_node_as_float(def) : 0.0f;
                if (def) lilv_node_free(def);
                if (min) lilv_node_free(min);
                if (max) lilv_node_free(max);
                // lilv_port_get_symbol returns a borrowed const node — do NOT free.
                const LilvNode* sym = lilv_port_get_symbol(plugin, port);
                if (sym) {
                    const char* symStr = lilv_node_as_string(sym);
                    if (symStr) paramIndex[symStr] = i;
                }
            }
        }
        lilv_node_free(audioClass);
        lilv_node_free(controlClass);
        lilv_node_free(inputClass);

        LilvNode* name = lilv_plugin_get_name(plugin);
        std::string nameStr = name ? lilv_node_as_string(name) : uri;
        if (name) lilv_node_free(name);

        auto* impl = new LilvPluginImpl(instance, std::move(nameStr),
                                        std::move(controls),
                                        std::move(audioIn),
                                        std::move(audioOut),
                                        std::move(paramIndex));
        lilv_instance_activate(instance);
        return impl;
    }

    std::string lastError() const override { return lastError_; }
    bool lilvLinked() const override { return true; }

private:
    int loadBundlesInDir(const std::string& dirPath) {
        if (dirPath.empty()) return 0;
        DIR* dir = opendir(dirPath.c_str());
        if (!dir) {
            lastError_ = "cannot open plugin dir: " + dirPath;
            return 0;
        }
        int loaded = 0;
        while (struct dirent* ent = readdir(dir)) {
            const std::string name = ent->d_name;
            if (name == "." || name == ".." || !endsWith(name, ".lv2")) {
                continue;
            }
            std::string fullPath = dirPath;
            if (!endsWith(fullPath, "/")) fullPath += "/";
            fullPath += name;
            struct stat st {};
            if (stat(fullPath.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) {
                continue;
            }
            if (loadedBundles_.count(fullPath) > 0) {
                ++loaded;
                continue;
            }
            // lilv_world_load_bundle expects a file:// URI with trailing '/'.
            const std::string withSlash = fullPath + "/";
            LilvNode* bundleUri =
                lilv_new_file_uri(world_, nullptr, withSlash.c_str());
            if (bundleUri) {
                lilv_world_load_bundle(world_, bundleUri);
                lilv_node_free(bundleUri);
                loadedBundles_.insert(fullPath);
                ++loaded;
            }
        }
        closedir(dir);
        return loaded;
    }

    LilvWorld* world_ = nullptr;
    std::set<std::string> loadedBundles_;
    std::string lastError_;
};

}  // namespace

void setLv2PluginDirs(const std::vector<std::string>& pluginDirs) {
    std::lock_guard<std::mutex> lock(g_dirsMutex);
    g_pluginDirs = pluginDirs;
}

Lv2Host* createLilvHost() {
    static LilvHostImpl host;
    return &host;
}

}  // namespace myguitar

#endif  // MYGUITAR_WITH_LILV
