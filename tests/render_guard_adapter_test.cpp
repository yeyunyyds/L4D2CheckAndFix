#include "../src/modules/render_guard_adapter.hpp"
#include <array>
#include <cassert>
using namespace caf_render;
struct Batch {
    std::array<unsigned,3> ids{0,1,2};
    std::array<unsigned,4> state{}, saved{};
    unsigned calls=0, undone=0, fail=3, writes=0;
    bool publish=true, safe=true, storage=true;
    auto keys() const {return ids;}
    unsigned capacity() const {return 3;}
    unsigned used() const {return state[0];}
    bool original(){++calls; return true;}
    bool commit(){return publish;}
    void rollback() noexcept {++undone; state=saved;}
    bool canRunInline() const {return safe;}
    unsigned count() const {return 3;}
    void run(unsigned i){assert(i==calls); ++calls;}
    bool hasStorage() const {return storage;}
    bool live(unsigned i) const {return i<used();}
    bool write(unsigned key,unsigned slot){
        assert(key==slot); ++writes;
        ++state[1]; state[2]|=1u<<key; ++state[3]; return true;
    }
};
struct Decal: Batch {
    unsigned reserve(unsigned k){++state[0]; return k==fail?65535u:k;}
};
struct Flex: Batch {
    unsigned* lookup(unsigned k){return k<used()?&ids[k]:nullptr;}
    unsigned* reserve(unsigned k){++state[0]; return k==fail?nullptr:&ids[k];}
};
int main(){
    Options o{true,true,true};
    for(unsigned i=0;i<3;++i){
        Decal d; Flex f;
        d.fail=f.fail=i;
        assert(!decalBatch(o,d) && !flexBatch(o,f));
        for(Batch* b:std::array<Batch*,2>{&d,&f})
            assert(b->state==b->saved && b->undone==1 && b->writes==i);
    }
    Decal d; d.publish=false;
    assert(!decalBatch(o,d) && d.state==d.saved && d.undone==1);
    Decal missing; missing.storage=false;
    assert(!decalBatch(o,missing) && !missing.writes && missing.undone==1);
    Flex full; full.state[0]=3;
    assert(flexBatch(o,full) && full.used()==3 && full.writes==3);
    Decal ok; assert(decalBatch(o,ok) && ok.writes==3 && !ok.undone);
    Batch s; shadowBatch(o,s); assert(s.calls==3);
    s.safe=false; shadowBatch(o,s); assert(s.calls==4);
    assert(decalBatch({},ok) && ok.calls==1 && ok.writes==3);
    assert(flexBatch({},full) && full.calls==1 && full.writes==3);
}
