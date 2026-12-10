#include "SplineClip.h"
#include <iostream>
int main(){
    using namespace ale;
    auto block=[](double a,double b,double duration){
        DecodedPoseClip p;p.duration=duration;DecodedTransformTrack t;
        DecodedCurve c;c.degree=1;c.knots={0,0,duration,duration};c.controls={a,b};
        t.translation[0]=c;p.tracks.push_back(t);return p;
    };
    SplineClip c;c.duration=2;c.frames=5;c.maxFrames=4;
    c.blocks={block(0,3,3),block(30,40,1)};
    auto check=[&](double time,double value){
        auto p=c.sample(time);return p&&p->transforms[0].translation[0]==value;
    };
    auto fail=[](int n){std::cerr<<"Spline clip check "<<n<<'\n';return n;};
    if(!check(0,0)||!check(.5,1)||!check(1,2))return fail(1);
    if(!check(1.5,30)||!check(1.75,35)||!check(2,40))return fail(2);
    if(c.sample(-1)||c.sample(2.01))return fail(3);
    c.blocks[1].duration=2;if(c.sample(2))return fail(4);
    c.blocks.pop_back();if(c.sample(0))return fail(5);
    c.frames=4;c.duration=1.5;
    if(!check(1.5,3))return fail(6);
    return 0;
}
