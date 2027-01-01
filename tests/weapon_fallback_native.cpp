// Compile as a separate x86 executable to exercise the production naked branch.
#include "../src/weapon_hull_guard.cpp"
namespace weapon_hull {
__declspec(naked) static void gotVelocity() {
    __asm {
        mov eax,esi
        ret
    }
}
__declspec(naked) static void gotCleanup() {
    __asm {
        mov eax,esi
        or eax,1
        ret
    }
}
__declspec(naked) static unsigned __cdecl route(void*) {
    __asm {
        push esi
        mov esi,[esp+8]
        call rejectedPlacement
        pop esi
        ret
    }
}
int checkFallback() {
    a_velocity=reinterpret_cast<std::uintptr_t>(&gotVelocity);
    a_cleanup=reinterpret_cast<std::uintptr_t>(&gotCleanup);
    unsigned weapon[0x224/4+1]{};
    if(route(weapon)!=1) return 1;
    weapon[0x224/4]=0x12345678;
    if(route(weapon)!=0x12345678) return 2;
    return 0;
}
}
int main() { return weapon_hull::checkFallback(); }
