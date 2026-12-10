#include "UniformCurve.h"
#include <limits>
int main(){
    using namespace ale;
    const std::array<double,4> knots{0,0,1,1};
    const std::array<std::uint8_t,2> bytes8{0,255};
    const std::array<std::uint8_t,4> bytes16{0,0,255,255};
    auto near=[](auto x,double v){return x&&std::abs(*x-v)<1e-9;};
    auto a=DecodeUniformCurve(bytes8,8,-2,6,knots,1);
    auto b=DecodeUniformCurve(bytes16,16,-2,6,knots,1);
    if(!a||!b||!near(a->sample(.25),0)||!near(b->sample(.5),2))return 1;
    const std::array<std::uint8_t,4> middle{0,128,0,128};
    auto c=DecodeUniformCurve(middle,16,0,1,knots,1);
    if(!c||!near(c->sample(.5),32768.0/65535))return 2;
    auto constant=DecodeUniformCurve(bytes8,8,3,3,knots,1);
    if(!constant||!near(constant->sample(.5),3))return 3;
    DecodedPoseClip clip;clip.duration=1;
    clip.tracks.emplace_back();clip.tracks[0].translation[0]=*a;
    clip.floats.push_back(*b);
    auto pose=clip.sample(.5);
    if(!pose||std::abs(pose->transforms[0].translation[0]-2)>1e-9||
       std::abs(pose->floats[0]-2)>1e-9)return 4;
    if(DecodeUniformCurve(bytes8,4,0,1,knots,1)||
       DecodeUniformCurve(std::span<const std::uint8_t>(bytes16).first(3),16,0,1,knots,1)||
       DecodeUniformCurve(bytes8,8,1,0,knots,1)||
       DecodeUniformCurve(bytes8,8,0,std::numeric_limits<double>::infinity(),knots,1))return 5;
    auto bad=knots;bad[2]=-1;
    if(DecodeUniformCurve(bytes8,8,0,1,bad,1)||
       DecodeUniformCurve(bytes8,8,0,1,knots,2))return 6;
    return 0;
}
