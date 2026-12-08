#include "decal_material_gate.hpp"
#include <cassert>
#include <cstdio>
#include <vector>
#include <cstring>
#include <cmath>
#include <limits>
using namespace caf_decal;
static void put32(std::vector<unsigned char>& v,std::size_t off,std::uint32_t x){std::memcpy(v.data()+off,&x,4);}
static void put16(std::vector<unsigned char>& v,std::size_t off,std::uint16_t x){std::memcpy(v.data()+off,&x,2);}
static void putfloat(std::vector<unsigned char>& v,std::size_t off,float x){std::memcpy(v.data()+off,&x,4);}
static std::vector<unsigned char> studio(){
    std::vector<unsigned char> data(800);
    std::memcpy(data.data(),"IDST",4);
    put32(data,4,49);put32(data,76,data.size());put32(data,156,64);
    put32(data,232,1);put32(data,236,240);
    put32(data,244,1);put32(data,252,16); // model starts 256
    put32(data,256+72,1);put32(data,256+76,148); // mesh starts 404
    put32(data,404+8,19495);
    return data;
}
static std::vector<unsigned char> linked(){
    std::vector<unsigned char> data(128);
    put16(data,48,19494);put16(data,50,0);put16(data,52,0);put16(data,54,0);
    data[47]=1;data[44]=3;
    putfloat(data,32,1.0f);
    put16(data,60,0xffff);put16(data,62,1);
    put16(data,64+48,1);data[64+47]=1;data[64+44]=3;putfloat(data,64+32,1.0f);
    put16(data,64+60,0);put16(data,64+62,0xffff);
    return data;
}
int main(){
    auto md=studio();auto lv=linked();
    auto run=[&](){return validate_decal_material({md.data(),md.size()},{{lv.data(),lv.size()},0,2,2});};
    assert(run().valid() && run().examined==2);
    put16(lv,48,19495);assert(run().reason==DecalMaterialFailure::bad_mesh_vertex);
    put16(lv,48,19494);
    put16(lv,50,1);assert(run().reason==DecalMaterialFailure::bad_tuple);
    put16(lv,50,0);
    lv[44]=65;assert(run().reason==DecalMaterialFailure::bad_bone);
    lv[44]=3;
    putfloat(lv,0,std::numeric_limits<float>::infinity());
    assert(run().reason==DecalMaterialFailure::bad_number);
    putfloat(lv,0,1.0f);
    put16(lv,62,0);assert(run().reason==DecalMaterialFailure::bad_list);
    put16(lv,62,1);
    put32(md,404+8,0);assert(run().reason==DecalMaterialFailure::bad_mesh_vertex);
    put32(md,404+8,19495);
    md[0]='?';assert(run().reason==DecalMaterialFailure::bad_studio);
    md[0]='I';
    assert(validate_decal_material({md.data(),md.size()},{{lv.data(),lv.size()},0,2,1}).reason==DecalMaterialFailure::bad_list);
    assert(validate_decal_material({md.data(),md.size()},{{lv.data(),lv.size()},0,0,2}).reason==DecalMaterialFailure::bad_list);
    assert(run().valid());
    // Optional pose-space contract: every referenced bone matrix must be
    // finite, not merely within the studiohdr_t bone index bounds.
    std::vector<unsigned char> pose(64*48);
    auto run_pose=[&](){return validate_decal_material(
        {md.data(),md.size()},{{lv.data(),lv.size()},0,2,2},
        {pose.data(),pose.size()});};
    assert(run_pose().valid());
    putfloat(pose,3*48+8,std::numeric_limits<float>::infinity());
    assert(run_pose().reason==DecalMaterialFailure::bad_number);
    putfloat(pose,3*48+8,0.0f);
    assert(validate_decal_material({md.data(),md.size()},
        {{lv.data(),lv.size()},0,2,2},
        {pose.data(),12}).reason==DecalMaterialFailure::bad_studio);
    std::puts("Offline packed material preflight: tuple, vertex, bone, nonfinite, cycle and capacity passed");
}
