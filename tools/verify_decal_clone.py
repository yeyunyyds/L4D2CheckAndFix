#!/usr/bin/env python3
"""Offline only: validate a private AddDecal clone and allocation decision.
The output bytes are never executed or written to disk. No game DLL is changed.
"""
import argparse
import hashlib
import struct
from pathlib import Path

BASE=0x10000000; BEGIN=0x83e0; END=0x891c; SITE=0x858b; CONT=0x85a5; CLEAN=0x88f5; PROBE=0x6ea00
CALLS={0x8437:0x2020,0x8449:0x3210,0x84ab:0x2180,0x8538:0x34e0,0x8571:0x6ea00,0x8586:0x3540,0x859a:0x6ea00,0x85ad:0x4a00,0x8603:0x7540,0x862e:0x7540,0x8656:0x8330,0x8695:0x7540,0x86ec:0x8330,0x8759:0x1fd0,0x876a:0x8200,0x87c2:0x45e0,0x87e4:0x71a0,0x882d:0x4770,0x884f:0x7230,0x88c8:0x6c70,0x88dc:0x72c0,0x8911:0x6e9c1}
SHA='a7efe8304d0e0bb5cfa87193d234670ea59ead1323d43a10da60b2fbd6f65d14'
WINDOW=bytes.fromhex('8bd88d045b8d04850f00000083e0f0e8616406008b4df08965b0')
MAX=32*1024*1024; SMALL=128*1024; MARGIN=128*1024

def policy(n,remaining):
    if n<0 or n>MAX//12: return ('skip',0)
    size=(n*12+15)&~15
    if size>MAX: return ('skip',0)
    return ('stack' if size<=SMALL and remaining is not None and remaining>=size+MARGIN+15 else 'heap',size)

def rel(src,target): return struct.pack('<I',(target-src-5)&0xffffffff)
def target(code,offset,base): return (base+offset+5+struct.unpack_from('<i',code,offset+1)[0])&0xffffffff

def make(raw,module,clone,helper):
    if hashlib.sha256(raw).hexdigest()!=SHA:
        raise ValueError('unsupported exact disk identity')
    original=raw[BEGIN-0xc00:END-0xc00]
    assert original[SITE-BEGIN:CONT-BEGIN]==WINDOW
    assert original[0:8].hex()=='558bec83ec74a170'
    assert original[0x8919-BEGIN:0x891c-BEGIN]==bytes.fromhex('c22c00')
    # Exact known PE layout; simulate loader HIGHLOW relocations in function.
    pe=struct.unpack_from('<I',raw,0x3c)[0]; opt=pe+24
    rva,size=struct.unpack_from('<II',raw,opt+96+5*8)
    assert rva==0x44a000
    foff=0x8c800; pos=0; code=bytearray(original); fixups=0
    while pos<size:
        page,n=struct.unpack_from('<II',raw,foff+pos); assert n>=8 and n%2==0 and pos+n<=size
        for i in range(foff+pos+8,foff+pos+n,2):
            typoff=struct.unpack_from('<H',raw,i)[0]; typ=typoff>>12; addr=page+(typoff&0xfff)
            if BEGIN<=addr<END and typ:
                assert typ==3 and addr+4<=END
                off=addr-BEGIN; v=struct.unpack_from('<I',code,off)[0]; struct.pack_into('<I',code,off,(v+module-BASE)&0xffffffff);fixups+=1
        pos+=n
    # All 22 external rel32 calls audited; 21 retained in clone, probe moved to stub.
    for site,dest in CALLS.items():
        off=site-BEGIN; assert code[off]==0xe8 and target(code,off,module+BEGIN)==module+dest
        if site!=0x859a: code[off+1:off+5]=rel(clone+off,module+dest)
    # Private clone extra context pointer at EBP+0x34; helper address is simulated.
    stub=bytearray(); labels={}; branches=[]; sb=clone+len(code)
    def emit(h): stub.extend(bytes.fromhex(h))
    def jump(t):
        src=sb+len(stub);stub.extend(b'\xe9'+rel(src,t))
    def call(t):
        src=sb+len(stub);stub.extend(b'\xe8'+rel(src,t))
    def jcc(op,label):
        at=len(stub); stub.extend(bytes([op,0])); branches.append((at,label))
    emit('8bd88bc45053ff7534') # EBX=count; push original ESP, count, context
    call(helper); emit('83c40c85c0'); jcc(0x74,'skip'); emit('83f801'); jcc(0x74,'native')
    emit('8945b08b4df0'); jump(clone+CONT-BEGIN)
    labels['native']=len(stub); emit('8d045b8d04850f00000083e0f0'); call(module+PROBE); emit('8b4df08965b0'); jump(clone+CONT-BEGIN)
    labels['skip']=len(stub);jump(clone+CLEAN-BEGIN)
    for at,label in branches:
        disp=labels[label]-at-2;assert -128<=disp<=127;stub[at+1]=disp&0xff
    off=SITE-BEGIN;code[off:CONT-BEGIN]=b'\xe9'+rel(clone+off,sb)+b'\x90'*(CONT-SITE-5)
    code[0x891a-BEGIN]=0x30 # extra argument, private clone only
    for site,dest in CALLS.items():
        if site!=0x859a: assert target(code,site-BEGIN,clone)==module+dest
    assert target(code,off,clone)==sb
    return code+stub,fixups,len(stub)

def main():
    if not __debug__:
        raise RuntimeError('assertions required; do not use python -O')
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('dll',type=Path)
    raw=parser.parse_args().dll.read_bytes()
    for module,clone,helper in [(0x10000000,0x30000000,0x40001000),(0x12270000,0x70000000,0x60001000),(0x70000000,0x10000000,0x50001000)]:
        code,n,s=make(raw,module,clone,helper)
        assert (len(code),n,s)==(1411,9,71)
        print(f'module={module:x} clone={clone:x} {len(code)} bytes, ASLR fixups={n}, stub={s} bytes, 21 external calls verified')
    for n,rem,want in [(174593,1048576,('heap',2095120)),(10000,1048576,('stack',120000)),(10000,131072,('heap',120000)),(10000,None,('heap',120000)),(-1,1048576,('skip',0)),(MAX//12,1048576,('heap',MAX)),(MAX//12+1,1048576,('skip',0)),(2147483647,1048576,('skip',0)),(0,1048576,('stack',0))]:
        assert policy(n,rem)==want,(n,policy(n,rem),want)
    print('9 policy cases passed; no executable code run')
if __name__=='__main__':
    main()
