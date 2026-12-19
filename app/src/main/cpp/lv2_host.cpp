// LV2 host — lilv implementation when linked, stub otherwise.
// The stub is what ships in this first slice until
// scripts/fetch_deps.sh + build_plugins_arm64.sh have been run on a
// dev machine. The stub never fakes a plugin: scan() returns empty,
// instantiate() returns nullptr, and the engine falls back to dry.
#include "lv2_host.h"

namespace myguitar {

namespace {

// Stub host: no lilv linked.
class StubLv2Host final : public Lv2Host {
public:
    std::vector<Lv2PluginInfo> scan(
        const std::vector<std::string>& /*pluginDirs*/) override {
        return {};  // No plugins — honest empty list, not a fake one.
    }
    Lv2Plugin* instantiate(const std::string& /*uri*/,
                           int /*sampleRate*/) override {
        return nullptr;
    }
    std::string lastError() const override {
        return "lilv not linked in this build (MYGUITAR_WITH_LILV=OFF). "
               "Run scripts/fetch_deps.sh and rebuild with "
               "-DMYGUITAR_WITH_LILV=ON to load GxBlueAmp / GxUltraCab.";
    }
    bool lilvLinked() const override { return false; }
};

#ifdef MYGUITAR_WITH_LILV
// Real lilv host — implemented in lv2_host_lilv.cpp (not in this slice
// until lilv/serd/sord are vendored). That file must:
//  - use lilv_world_load_all / lilv_world_get_all_plugins to scan,
//  - read each plugin's TTL for ports, min/max/default, role,
//  - instantiate with lilv_plugin_instantiate, connect audio ports,
//  - implement atom:Path for NAM-LV2 model-file selection (Step 4),
//  - do all of the above OFF the audio thread; process() does no
//    allocation, no file I/O, no locking.
Lv2Host* createLilvHost();
#endif

}  // namespace

Lv2Host* createLv2Host() {
#ifdef MYGUITAR_WITH_LILV
    return createLilvHost();
#else
    static StubLv2Host host;
    return &host;
#endif
}

}  // namespace myguitar
