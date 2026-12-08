#pragma once
#include <windows.h>
namespace caf_decal {
// Original CStudioRender::DrawMultiBoneDecals x86 member ABI. No install here.
using DrawMultiBoneClone = bool (__thiscall*)(void*,void*,void*,void*);
// Single entry detour once exact-module/entry/pinned-clone preflight exists.
bool __fastcall wrapped_multi_bone_decal(void* self,void* unused_edx,
                                         void* builder,void* material,
                                         void* studiohdr) noexcept;
#ifdef CAF_DECAL_RENDER_WRAPPER_TEST
void test_set_multi_bone_clone(DrawMultiBoneClone p) noexcept;
#endif
}
