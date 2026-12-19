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

}  // namespace

#ifdef MYGUITAR_WITH_LILV
// Real lilv host — implemented in lv2_host_lilv.cpp.
Lv2Host* createLilvHost();
#endif

Lv2Host* createLv2Host() {
#ifdef MYGUITAR_WITH_LILV
    return createLilvHost();
#else
    static StubLv2Host host;
    return &host;
#endif
}

#ifndef MYGUITAR_WITH_LILV
void setLv2PluginDirs(const std::vector<std::string>& /*pluginDirs*/) {}
#endif

}  // namespace myguitar
