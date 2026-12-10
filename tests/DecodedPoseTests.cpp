#include "DecodedPose.h"
#include <limits>
int main(){
    using namespace ale;
    auto line=[](double a,double b){return DecodedCurve{{0,0,1,1},{a,b},1};};
    auto near=[](double a,double b){return std::abs(a-b)<1e-10;};
    DecodedPoseClip clip;clip.duration=1;
    DecodedTransformTrack track;
    track.reference.translation={1,2,3};
    track.translation[0]=line(1,5);
    track.scale[2]=line(1,2);
    track.rotation={line(0,0),line(0,0),line(0,1),line(1,0)};
    clip.tracks.push_back(track);
    clip.tracks.emplace_back();
    clip.floats.push_back(line(0,10));
    auto p=clip.sample(.5);
    if(!p||p->transforms.size()!=2||p->floats.size()!=1)return 1;
    const auto& t=p->transforms[0];
    if(!near(t.translation[0],3)||!near(t.translation[1],2)||
       !near(t.translation[2],3)||!near(t.scale[2],1.5)||
       !near(t.rotation[2],std::sqrt(.5))||!near(t.rotation[3],std::sqrt(.5))||
       !near(p->floats[0],5))return 2;
    auto start=clip.sample(0),end=clip.sample(1);
    if(!start||!end||!near(start->transforms[0].rotation[3],1)||
       !near(end->transforms[0].rotation[2],1))return 3;
    if(clip.sample(-.1)||clip.sample(1.1)||clip.sample(std::numeric_limits<double>::quiet_NaN()))return 4;
    clip.tracks[0].rotation[0].reset();
    if(clip.sample(.5))return 5;
    clip.tracks[0].rotation={line(0,0),line(0,0),line(0,0),line(0,0)};
    if(clip.sample(.5))return 6;
    if(!NormalizeQuaternion({1e300,0,0,1e300})||!NormalizeQuaternion({1e-300,0,0,0})||
       NormalizeQuaternion({0,0,0,0}))return 7;
    return 0;
}
