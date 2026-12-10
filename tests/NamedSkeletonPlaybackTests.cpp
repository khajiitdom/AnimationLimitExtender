#include "NamedSkeletonPlayback.h"
#include <iostream>
int main(){
    using namespace ale;
    PreparedSplinePlayback a;
    a.clip.duration=1;a.clip.frames=2;a.clip.maxFrames=2;
    DecodedPoseClip block;block.duration=1;block.tracks.resize(2);
    block.tracks[0].reference.translation={5,0,0};
    a.clip.blocks.push_back(block);
    a.binding.skeletonName="Root";a.binding.transforms=2;
    a.annotations.duration=1;a.annotations.tracks={{"Root",{}},{"Child",{{.5,"hit"}}}};
    SkeletonData s;s.name="Root";s.reference.resize(2);s.boneNames={"Root","Child"};
    auto fail=[](int n){std::cerr<<"Named skeleton check "<<n<<'\n';return n;};
    if(CheckSkeletonEvidence(a,s)!=SkeletonEvidence::Matched)return fail(1);
    auto pose=AdvanceNamedSkeletonPlayback(a,s,0,.5,false);
    if(!pose||pose->pose.transforms[0].translation!=Vec3{5,0,0}||
       pose->events.size()!=1)return fail(2);
    a.annotations.tracks[1].name.clear();
    if(CheckSkeletonEvidence(a,s)!=SkeletonEvidence::MissingNames||
       AdvanceNamedSkeletonPlayback(a,s,0,.5,false))return fail(3);
    a.annotations.tracks[1].name="Child";
    std::swap(s.boneNames[0],s.boneNames[1]);
    if(CheckSkeletonEvidence(a,s)!=SkeletonEvidence::OrderMismatch)return fail(4);
    a.binding.transformMap={1,0};
    pose=AdvanceNamedSkeletonPlayback(a,s,0,.5,false);
    if(!pose||pose->pose.transforms[1].translation!=Vec3{5,0,0})return fail(5);
    s.name="Other";if(CheckSkeletonEvidence(a,s)!=SkeletonEvidence::NameMismatch)return fail(6);
    s.name="Root";s.boneNames[0]="Root";
    if(CheckSkeletonEvidence(a,s)!=SkeletonEvidence::OrderMismatch)return fail(7);
    s.boneNames[0]="Child";a.binding.floats=1;a.binding.floatMap={4};
    if(CheckSkeletonEvidence(a,s)!=SkeletonEvidence::ShapeMismatch)return fail(8);
    return 0;
}
