#include "weapon_hull_policy.hpp"
#include <cassert>
#include <limits>

int main() {
    using namespace weapon_hull;
    float pose[12]={1,0,0,100,0,1,0,-200,0,0,1,300};
    assert(matrix(pose));
    pose[11]=std::numeric_limits<float>::quiet_NaN(); assert(!matrix(pose));
    pose[11]=std::numeric_limits<float>::infinity(); assert(!matrix(pose));
    pose[11]=1000001.f; assert(!matrix(pose));
    pose[11]=1000000.f; assert(matrix(pose));
    pose[0]=0; assert(!matrix(pose)); pose[0]=1;
    pose[0]=9; assert(!matrix(pose)); pose[0]=1;
    float angle[3]={-180,90,0}; assert(angles(angle));
    angle[2]=std::numeric_limits<float>::infinity(); assert(!angles(angle));
    assert(list(0,sentinel,sentinel,10,true)==ListState::empty);
    assert(list(0,0,sentinel,10,true)==ListState::inconsistent);
    assert(list(0,sentinel,0,10,true)==ListState::inconsistent);
    assert(list(1,0,sentinel,10,true)==ListState::normal);
    assert(list(1,9,sentinel,10,true)==ListState::normal);
    assert(list(1,10,sentinel,10,true)==ListState::inconsistent);
    assert(list(1,sentinel,sentinel,10,true)==ListState::inconsistent);
    assert(list(11,0,sentinel,10,true)==ListState::inconsistent);
    assert(list(1,0,sentinel,10,false)==ListState::inconsistent);
}
