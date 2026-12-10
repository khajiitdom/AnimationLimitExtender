#include "InterleavedPose.h"
#include <limits>
int main(){
    using namespace ale;
    InterleavedPoseClip c;
    c.duration=2;c.frames=3;c.tracks=2;c.floatTracks=1;
    c.transforms.resize(6);c.floats={0,10,20};
    c.transforms[2].translation[0]=4;
    c.transforms[4].translation[0]=8;
    c.transforms[3].rotation={0,0,1,0};
    c.transforms[5].rotation={0,0,-1,0};
    c.transforms[2].scale[1]=3;
    auto near=[](double a,double b){return std::abs(a-b)<1e-9;};
    auto p=c.sample(.5);
    if(!p||p->transforms.size()!=2||p->floats.size()!=1||
       !near(p->transforms[0].translation[0],2)||!near(p->transforms[0].scale[1],2)||
       !near(p->transforms[1].rotation[2],std::sqrt(.5))||!near(p->floats[0],5))return 1;
    p=c.sample(1.5);
    if(!p||!near(std::abs(p->transforms[1].rotation[2]),1)||!near(p->floats[0],15))return 2;
    p=c.sample(2);
    if(!p||!near(p->transforms[0].translation[0],8)||!near(p->floats[0],20))return 3;
    if(c.sample(-1)||c.sample(3)||c.sample(std::numeric_limits<double>::quiet_NaN()))return 4;
    c.transforms[2].rotation={0,0,0,0};
    if(c.sample(.5))return 5;
    c.transforms[2].rotation={0,0,0,1};
    c.floats.pop_back();
    if(c.sample(0))return 6;
    c.floats.push_back(20);c.transforms.pop_back();
    if(c.sample(0))return 7;
    return 0;
}
