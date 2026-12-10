#include "SkeletonPose.h"
#include "InterleavedPose.h"
#include <limits>
int main(){
    using namespace ale;
    std::vector<DecodedTransform> ref(5);
    for(std::size_t i=0;i<ref.size();++i)ref[i].translation[0]=100+i;
    InterleavedPoseClip clip;
    clip.duration=2;clip.frames=2;clip.tracks=2;clip.floatTracks=1;
    clip.transforms.resize(4);clip.floats={0,4};
    clip.transforms[0].translation[0]=10;
    clip.transforms[1].translation[0]=20;
    clip.transforms[2].translation[0]=14;
    clip.transforms[3].translation[0]=28;
    auto p=clip.sample(1);
    if(!p)return 1;
    std::array<std::uint16_t,2> map{4,1};
    auto mapped=AssembleSkeletonPose(*p,ref,map,false);
    if(!mapped||mapped->transforms.size()!=5||mapped->floats.size()!=1)return 2;
    if(mapped->transforms[4].translation[0]!=12||
       mapped->transforms[1].translation[0]!=24||mapped->floats[0]!=2)return 3;
    for(auto i:{0,2,3})if(mapped->transforms[i].translation!=ref[i].translation)return 4;
    if(AssembleSkeletonPose(*p,ref,{},true))return 5;
    std::vector<DecodedTransform> ref97(97);
    DecodedPoseClip::Pose pose97;pose97.transforms.resize(97);
    pose97.transforms[96].translation[2]=9;
    if(AssembleSkeletonPose(pose97,ref97,{},false))return 6;
    auto identity=AssembleSkeletonPose(pose97,ref97,{},true);
    if(!identity||identity->transforms[96].translation[2]!=9)return 7;
    p->transforms[0].rotation={0,0,0,0};
    if(AssembleSkeletonPose(*p,ref,map,false))return 8;
    p->transforms[0].rotation={0,0,0,1};
    p->floats[0]=std::numeric_limits<double>::infinity();
    if(AssembleSkeletonPose(*p,ref,map,false))return 9;
    p->floats[0]=2;map[1]=4;
    if(AssembleSkeletonPose(*p,ref,map,false))return 10;
    return 0;
}
