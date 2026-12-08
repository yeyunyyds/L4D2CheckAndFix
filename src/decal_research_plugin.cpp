// Standalone offline experiment; active repair is explicitly opt-in.
#include <windows.h>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <cstdint>
#include "l4n/l4n_plugin.h"
#include "decal_preflight.hpp"
#include "studio_log.hpp"
namespace {
INIT_ONCE once=INIT_ONCE_STATIC_INIT;
bool enabled=false;
BOOL CALLBACK configure(PINIT_ONCE,PVOID,PVOID*) {
    HMODULE self=nullptr;
    wchar_t path[4096]{};
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&configure),&self)) return TRUE;
    DWORD n=GetModuleFileNameW(self,path,_countof(path));
    if(!n || n>=_countof(path)) return TRUE;
    auto* slash=wcsrchr(path,L'\\'); if(!slash) return TRUE;
    const auto cap=_countof(path)-static_cast<size_t>(slash+1-path);
    if(wcscpy_s(slash+1,cap,L"L4D2DecalResearch.ini")) return TRUE;
    enabled=GetPrivateProfileIntW(L"DecalResearch",L"Enabled",0,path)==1;
    if(!enabled) return TRUE;
    caf_decal::set_active(GetPrivateProfileIntW(L"DecalResearch",L"ActiveFix",0,path)==1);
    caf_decal::set_render_audit(GetPrivateProfileIntW(L"DecalResearch",L"RenderAudit",0,path)==1);
    caf_decal::set_render_fix(GetPrivateProfileIntW(L"DecalResearch",L"RenderFix",0,path)==1);
    if(wcscpy_s(slash+1,cap,L"L4D2DecalResearch.log")) return TRUE;
    HANDLE h=CreateFileW(path,FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    caf_studio::setLogFile(h);
    return TRUE;
}
void init(){InitOnceExecuteOnce(&once,configure,nullptr,nullptr);}
class Plugin final:public IL4NPlugin {
public:
    const char* GetName() override {return "L4D2DecalResearch";}
    const char* GetVersion() override {return "0.6.0-render-guard-experimental";}
    void OnModuleLoaded(const char* name,std::uintptr_t h) override {
        if(!name || (_stricmp(name,"studiorender") && _stricmp(name,"studiorender.dll"))) return;
        init(); if(enabled) caf_decal::observe_module(reinterpret_cast<HMODULE>(h));
    }
    void OnGameLaunch() override {init(); if(enabled) caf_decal::preflight();}
};
}
extern "C" __declspec(dllexport) IL4NPlugin* GetL4NPluginInstance(){static Plugin p;return &p;}
