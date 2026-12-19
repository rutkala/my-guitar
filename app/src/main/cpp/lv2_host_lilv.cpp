// Real lilv LV2 host — compiled only when MYGUITAR_WITH_LILV=ON and
// lilv/serd/sord/sratom/zix are vendored (scripts/fetch_deps.sh +
// scripts/build_plugins_arm64.sh). See lv2_host.h for the interface.
//
// Rules: all scanning / instantiation happens OFF the audio thread.
// process() does no allocation, no file I/O, no locking — it just runs
// the instantiated plugin on the pre-connected buffers.
// Control ports are set from their TTL defaults at instantiate time;
// the generic slider UI (Step 3) drives setParam() off the audio thread.
// GxUltraCab is STEREO (in/out + in1/out1): the host feeds the same
// mono signal to both inputs and mixes both outputs (average) back
// to mono, so a mono guitar chain works with a stereo cab.
// GxUltraCab takes NO IR file (Faust filter cab sim) — do not pass one.
#ifdef MYGUITAR_WITH_LILV

#include <cstring>
#include <map>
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
constexpr const char* kLv2CoreOutputPort =
    "http://lv2plug.in/ns/lv2core#OutputPort";

class LilvPluginImpl final : public Lv2Plugin {
public:
    LilvPluginImpl(LilvInstance* instance, std::string name,
                   std::vector<float> controlValues,
                   std::vector<uint32_t> audioInPorts,
                   std::vector<uint32_t> audioOutPorts,
                   bool stereo)
        : instance_(instance),
          name_(std::move(name)),
          controls_(std::move(controlValues)),
          audioIn_(std::move(audioInPorts)),
          audioOut_(std::move(audioOutPorts)),
          stereo_(stereo) {}

    ~LilvPluginImpl() override {
        if (instance_) {
            lilv_instance_deactivate(instance_);
            lilv_instance_free(instance_);
        }
    }

    void process(float* data, int n) override {
        if (!instance_) return;
        if (audioOut_.size() <= 1) {
            // Mono plugin: connect ports to this block's buffer, run once.
            connectPorts(data, scratch_.data());
            lilv_instance_run(instance_, static_cast<uint32_t>(n));
            return;
        }
        // Stereo plugin: run in place on data for out0, and into a
        // scratch buffer for out1, then average. Scratch is pre-sized
        // at instantiate time (max block 8192); larger blocks run in
        // chunks so process() never allocates.
        int done = 0;
        while (done < n) {
            const int chunk =
                std::min<int>(n - done, static_cast<int>(scratch_.size()));
            std::memcpy(scratch_.data(), data + done,
                        static_cast<size_t>(chunk) * sizeof(float));
            // Reconnect ports for this chunk's buffers.
            connectPorts(data + done, scratch_.data());
            lilv_instance_run(instance_, static_cast<uint32_t>(chunk));
            for (int i = 0; i < chunk; ++i) {
                data[done + i] = 0.5f * (data[done + i] + scratch_[i]);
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

    std::string name() const override { return name_; }
    bool isLoaded() const override { return instance_ != nullptr; }

    // Called once, off the audio thread, after instantiate: connect all
    // ports to the host buffers (mono data buffer + scratch for stereo).
    void connectPorts(float* data, float* scratch) {
        // Audio inputs all point at the same mono buffer.
        for (uint32_t p : audioIn_) {
            lilv_instance_connect_port(instance_, p, data);
        }
        // Audio outputs: first -> data, rest -> scratch.
        for (size_t i = 0; i < audioOut_.size(); ++i) {
            lilv_instance_connect_port(instance_, audioOut_[i],
                                       i == 0 ? data : scratch);
        }
        // Control ports point at the controls_ array (indexed by port).
        for (const auto& kv : paramIndex_) {
            lilv_instance_connect_port(instance_, kv.second,
                                       &controls_[kv.second]);
        }
    }

    void setParamIndex(std::map<std::string, uint32_t> index) {
        paramIndex_ = std::move(index);
    }

private:
    LilvInstance* instance_ = nullptr;
    std::string name_;
    std::vector<float> controls_;  // indexed by port index
    std::vector<uint32_t> audioIn_;
    std::vector<uint32_t> audioOut_;
    bool stereo_ = false;
    std::vector<float> scratch_ = std::vector<float>(8192, 0.0f);
    std::map<std::string, uint32_t> paramIndex_;  // symbol -> port index
};

class LilvHostImpl final : public Lv2Host {
public:
    explicit LilvHostImpl(std::vector<std::string> pluginDirs)
        : pluginDirs_(std::move(pluginDirs)) {
        world_ = lilv_world_new();
        for (const auto& dir : pluginDirs_) {
            lilv_world_add_bundle_path(world_, dir.c_str());
        }
        lilv_world_load_all(world_);
    }

    ~LilvHostImpl() override {
        if (world_) lilv_world_free(world_);
    }

    std::vector<Lv2PluginInfo> scan(
        const std::vector<std::string>& /*pluginDirs*/) override {
        std::vector<Lv2PluginInfo> out;
        const LilvPlugins* plugins = lilv_world_get_all_plugins(world_);
        LILV_FOREACH(plugins, it, plugin) {
            Lv2PluginInfo info;
            LilvNode* uri = lilv_plugin_get_uri(plugin);
            info.uri = lilv_node_as_string(uri);
            const LilvNode* name = lilv_plugin_get_name(plugin);
            info.name = name ? lilv_node_as_string(name) : info.uri;
            info.available = true;
            // Role by name (GxBlueAmp -> amp, GxUltraCab -> cab).
            // A TTL-class based role check is a Step 3 refinement.
            info.role = "utility";
            if (info.name.find("Amp") != std::string::npos ||
                info.name.find("Plexi") != std::string::npos) {
                info.role = "amp";
            } else if (info.name.find("Cab") != std::string::npos) {
                info.role = "cab";
            }
            out.push_back(std::move(info));
            lilv_node_free(uri);
        }
        return out;
    }

    Lv2Plugin* instantiate(const std::string& uri, int sampleRate) override {
        const LilvPlugins* plugins = lilv_world_get_all_plugins(world_);
        const LilvPlugin* plugin = nullptr;
        LILV_FOREACH(plugins, it, p) {
            LilvNode* u = lilv_plugin_get_uri(p);
            if (uri == lilv_node_as_string(u)) {
                plugin = p;
                lilv_node_free(u);
                break;
            }
            lilv_node_free(u);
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
            const bool isControl =
                lilv_port_is_a(plugin, port, controlClass);
            const bool isInput = lilv_port_is_a(plugin, port, inputClass);
            if (isAudio) {
                (isInput ? audioIn : audioOut).push_back(i);
            } else if (isControl) {
                LilvNode* def = nullptr;
                LilvNode* min = nullptr;
                LilvNode* max = nullptr;
                lilv_port_get_range(plugin, port, &def, &min, &max);
                controls[i] = def ? lilv_node_as_float(def) : 0.0f;
                if (def) lilv_node_free(def);
                if (min) lilv_node_free(min);
                if (max) lilv_node_free(max);
                LilvNode* sym = lilv_port_get_symbol(plugin, port);
                if (sym) {
                    paramIndex[lilv_node_as_string(sym)] = i;
                    lilv_node_free(sym);
                }
            }
        }
        lilv_node_free(audioClass);
        lilv_node_free(controlClass);
        lilv_node_free(inputClass);

        const LilvNode* name = lilv_plugin_get_name(plugin);
        std::string nameStr =
            name ? lilv_node_as_string(name) : uri;
        auto* impl = new LilvPluginImpl(instance, nameStr, controls,
                                        audioIn, audioOut,
                                        audioOut.size() > 1);
        impl->setParamIndex(std::move(paramIndex));
        lilv_instance_activate(instance);
        return impl;
    }

    std::string lastError() const override { return lastError_; }
    bool lilvLinked() const override { return true; }

private:
    LilvWorld* world_ = nullptr;
    std::vector<std::string> pluginDirs_;
    std::string lastError_;
};

}  // namespace

Lv2Host* createLilvHost() {
    // Plugin dirs are set by the app at startup (assets/plugins copied
    // to the app-private files dir, plus any user-imported bundles).
    // The dirs are passed via a static set by the JNI layer before the
    // first scan; default is the bundled assets path.
    static LilvHostImpl host({"/data/data/com.myguitar.app/files/plugins"});
    return &host;
}

}  // namespace myguitar

#endif  // MYGUITAR_WITH_LILV
