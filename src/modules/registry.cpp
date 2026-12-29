#include "world_decal.hpp"
#include "registry.hpp"
#include "bone_cache_guard.hpp"
#include "decal/decal_preflight.hpp"
#include "../core/runtime.hpp"
#include "../weapon_hull_guard.hpp"
#include "../studio_model_diagnostics.h"
#include "studio_lod_guard.hpp"
#include "../studio_log.hpp"
#include <cstring>
#include <cstdio>
namespace caf_modules {
namespace {
using caf_core::Module;
Module bone{"BoneCacheGuard",static_cast<LONG>(caf_core::State::waiting)};
Module weapon{"WeaponTeleport",static_cast<LONG>(caf_core::State::waiting)};
Module hull{"IVPHullGuard",static_cast<LONG>(caf_core::State::waiting)};
Module studio{"StudioModel",static_cast<LONG>(caf_core::State::waiting)};
Module lod{"StudioLODGuard",static_cast<LONG>(caf_core::State::waiting)};
Module surface{"SurfaceDecalGuard",static_cast<LONG>(caf_core::State::waiting)};
Module displacement{"DisplacementDecalGuard",static_cast<LONG>(caf_core::State::waiting)};
Module decal{"Decal",static_cast<LONG>(caf_core::State::waiting)};
INIT_ONCE probeOnce=INIT_ONCE_STATIC_INIT;
BOOL CALLBACK probeProfiles(PINIT_ONCE,PVOID,PVOID*) {
    constexpr const char* studioHash="a7efe8304d0e0bb5cfa87193d234670ea59ead1323d43a10da60b2fbd6f65d14";
    constexpr const char* engineHash="d451800729322f25bfc65d58a408edb4f4243a8ea8c26fabccbba4bc7ecc1db3";
    auto probe=[](const wchar_t* key,const char* name,const wchar_t* image,const char* hash){
        if(!caf_core::setting(L"RenderGuardDiagnostics",key,false))return;
        HMODULE h=GetModuleHandleW(image);
        const char* status=!h?"missing":(caf_core::verifyDisk(h,hash)?"matched":"unverified");
        char line[180]{};
        sprintf_s(line,"guard=%s probe=requested profile=%s protection=inactive",name,status);
        caf_core::log(line);
    };
    probe(L"FlexVertexProbe","FlexVertexGuard",L"studiorender.dll",studioHash);
    probe(L"DecalVertexProbe","DecalVertexGuard",L"studiorender.dll",studioHash);
    probe(L"DisplacementShadowProbe","DisplacementShadowGuard",L"engine.dll",engineHash);
    return TRUE;
}
INIT_ONCE once=INIT_ONCE_STATIC_INIT;
BOOL CALLBACK configure(PINIT_ONCE,PVOID,PVOID*) {
    caf_core::initialize();
    const bool b=caf_core::setting(L"BoneCacheGuard",L"Enabled",false);
    const bool a=caf_core::setting(L"WeaponHull",L"TransformGuard",false);
    const bool h=caf_core::setting(L"WeaponHull",L"HullGuard",false);
    const bool s=caf_core::setting(L"StudioModel",L"Enabled",false);
    const bool l=caf_core::setting(L"StudioLODGuard",L"Enabled",false);
    const bool d=caf_core::setting(L"Decal",L"Enabled",false);
    if(!caf_core::setting(L"SurfaceDecalGuard",L"Enabled",false))caf_core::disable(surface);
    if(!caf_core::setting(L"DisplacementDecalGuard",L"Enabled",false))caf_core::disable(displacement);
    if(!b)caf_core::disable(bone);
    if(!a)caf_core::disable(weapon);
    if(!h)caf_core::disable(hull);
    if(!s)caf_core::disable(studio);
    if(!l)caf_core::disable(lod);
    if(!d)caf_core::disable(decal);
    if(d) {
        const bool add=caf_core::setting(L"Decal",L"ActiveFix",false);
        const bool render=caf_core::setting(L"Decal",L"RenderFix",false);
        const bool audit=caf_core::setting(L"Decal",L"RenderAudit",false);
        caf_decal::configure(&decal,add,render,audit);
    }
    weapon_hull::configure(a,h,caf_core::log);
    studio_model::configure(s);
    studio_lod_guard::configure(l);
    caf_studio::logDiagnostic(s?"studio_model config=enabled":"studio_model config=disabled");
    return TRUE;
}
void initialize() noexcept {InitOnceExecuteOnce(&once,configure,nullptr,nullptr);}
template<class Fn>
void execute(Module& m,Fn fn) noexcept {
    if(!caf_core::begin(m))return;
    bool ok=false;
    try {ok=fn();}
    catch(...) {caf_core::fail(m,"installer_exception_no_retry");return;}
    caf_core::finish(m,ok,ok?"installed":"identity_conflict_or_install_failed");
}
bool matches(const char* actual,const char* expected) noexcept {
    if(!actual)return false;
    if(!_stricmp(actual,expected))return true;
    char name[80]{};
    const auto n=std::strlen(expected);
    if(n+4>=sizeof(name))return false;
    std::memcpy(name,expected,n);
    std::memcpy(name+n,".dll",5);
    return !_stricmp(actual,name);
}
}
void onModuleLoaded(const char* name,HMODULE handle) noexcept {
    if(!name)return;
    const bool server=matches(name,"server");
    const bool physics=matches(name,"vphysics");
    const bool renderer=matches(name,"studiorender");
    if(!server&&!physics&&!renderer)return;
    initialize();
    if(server) {
        execute(bone,[&](){return bone_cache::install(handle);});
        execute(weapon,[&](){
            weapon_hull::install(handle,true,caf_core::verifyDisk);
            return weapon_hull::active(true);
        });
    } else if(physics) {
        execute(hull,[&](){
            weapon_hull::install(handle,false,caf_core::verifyDisk);
            return weapon_hull::active(false);
        });
    } else if(handle==GetModuleHandleW(L"studiorender.dll")) {
        caf_decal::observe_module(handle);
        execute(studio,[&](){
            studio_model::tryInstall();
            return studio_model::installed();
        });
        execute(lod,[&](){return studio_lod_guard::tryInstall(handle);});
    }
}
void onGameLaunch() noexcept {
    initialize();
    // Studio VTable replacement retains the original launch-time check.
    // Do not install server or vphysics inline patches from here.
    if(HMODULE render=GetModuleHandleW(L"studiorender.dll")) {
        execute(studio,[](){studio_model::tryInstall();return studio_model::installed();});
        execute(lod,[&](){return studio_lod_guard::tryInstall(render);});
    }
    if(HMODULE engine=GetModuleHandleW(L"engine.dll")) {
        execute(surface,[&](){return world_decal::install(engine,false);});
        execute(displacement,[&](){return world_decal::install(engine,true);});
    }
    InitOnceExecuteOnce(&probeOnce,probeProfiles,nullptr,nullptr);
    caf_core::report(surface);
    caf_core::report(displacement);
    caf_decal::preflight();
    weapon_hull::reportLaunch();
    caf_core::report(bone);
    caf_core::report(weapon);
    caf_core::report(hull);
    caf_core::report(studio);
    caf_core::report(lod);
    caf_core::report(decal);
}
}
