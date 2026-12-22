// Exercise the actual Win32 gates with synthetic engine stack frames.
#include "../src/modules/world_decal.cpp"
#include <cassert>
namespace world_decal {
__declspec(naked) void normalPath() {
    __asm {
        mov eax, 1
        ret
    }
}
__declspec(naked) void skipPath() {
    __asm {
        xor eax, eax
        ret
    }
}
__declspec(naked) void beginPath() {
    __asm {
        mov eax, 2
        ret
    }
}
__declspec(naked) int probeDisp(void*, int) {
    __asm {
        push ebp
        mov ebp, [esp+8]
        mov eax, [esp+12]
        mov ecx, 123
        call dispGate
        pop ebp
        ret
    }
}
__declspec(naked) int probeSurface(int, void*) {
    __asm {
        push esi
        mov ecx, [esp+8]
        mov esi, [esp+12]
        call surfaceGate
        pop esi
        ret
    }
}
void runTests() {
    int frame[1024]={};
    int* fp=frame+1023;
    dispResume=surfaceResume=reinterpret_cast<BYTE*>(&normalPath);
    dispNext=surfaceNext=reinterpret_cast<BYTE*>(&skipPath);
    dispBegin=reinterpret_cast<BYTE*>(&beginPath);
    assert(probeSurface(0,nullptr)==0);
    assert(probeSurface(1,frame)==1);
    fp[-0xa0c/4]=10;
    fp[-0xa20/4]=24;
    fp[-0xa00/4]=9;
    auto& init=reinterpret_cast<BYTE*>(fp)[-0x9f9];
    init=1;
    assert(probeDisp(fp,4)==2 && fp[-0xa2c/4]==4);
    assert(probeDisp(fp,10)==2);
    assert(probeDisp(fp,11)==0 && fp[-0xa28/4]==123);
    assert(probeDisp(fp,2)==0);
    init=0;
    assert(probeDisp(fp,4)==1);
    fp[-0xa20/4]=5;
    assert(probeDisp(fp,4)==0);
    assert(probeDisp(fp,3)==1);
    assert(!install(nullptr,true) && !install(nullptr,false));
}
}
int main() { world_decal::runTests(); }
