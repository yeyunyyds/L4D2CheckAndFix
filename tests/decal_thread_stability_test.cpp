#include "decal_thread_stability.hpp"
#include <cassert>
#include <cstdio>

using namespace caf_decal;
int main(){
    const std::uint32_t a[]={11,22,33}, reordered[]={33,11,22}, b[]={11,22,44};
    StabilityTracker t;
    assert(!t.observe(a,3,0));
    assert(!t.observe(reordered,3,100));
    assert(!t.observe(a,3,200));
    assert(!t.observe(reordered,3,300));
    assert(t.observe(a,3,400));
    assert(t.samples==5 && t.changes==0);
    assert(!t.observe(b,3,500)); // equal counts, different identity
    assert(t.changes==1 && t.consecutive==1);
    assert(!t.observe(a,3,600));
    assert(!t.observe(a,2,700)); // count change resets interval
    assert(t.changes==3 && t.consecutive==1);
    for(unsigned i=1;i<4;++i) assert(!t.observe(a,2,700+100*i));
    assert(t.observe(a,2,1100));
    StabilityTracker rapid;
    for(unsigned i=0;i<8;++i) assert(!rapid.observe(a,3,i));
    assert(rapid.observe(a,3,400));
    StabilityTracker sparse;
    assert(!sparse.observe(a,3,0));
    assert(!sparse.observe(a,3,500)); // time alone insufficient
    assert(!sparse.observe(a,3,600));
    assert(!sparse.observe(a,3,700));
    assert(sparse.observe(a,3,800));
    const std::uint32_t duplicate[]={11,11};
    assert(!sparse.observe(duplicate,2,900));
    assert(!sparse.observe(a,3,1000));
    assert(!sparse.observe(nullptr,1,1100));
    assert(!sparse.observe(nullptr,stability_capacity+1,1200));
    std::puts("read-only thread stability policy tests passed");
}
