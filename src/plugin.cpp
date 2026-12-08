#include <windows.h>
#include <cstdint>
#include "l4n/l4n_plugin.h"
#include "modules/registry.hpp"
static_assert(sizeof(void*)==4,"x86 only");
namespace {
class Plugin final : public IL4NPlugin {
public:
 const char* GetName() override {return "L4D2CheckAndFix";}
 const char* GetVersion() override {return "0.6.1-framework-v2-decal-integrated";}
 void OnModuleLoaded(const char* name,std::uintptr_t handle) override {
     caf_modules::onModuleLoaded(name,reinterpret_cast<HMODULE>(handle));
 }
 void OnGameLaunch() override {caf_modules::onGameLaunch();}
};
}
extern "C" __declspec(dllexport) IL4NPlugin* GetL4NPluginInstance() {
    static Plugin plugin;
    return &plugin;
}
