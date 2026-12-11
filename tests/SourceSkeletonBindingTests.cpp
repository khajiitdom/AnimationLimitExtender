#include "SourceSkeletonBinding.h"
#include "fixtures/ExtendedSkeletonFixture.h"
#include <iostream>
int main(){
    using namespace ale;
    auto fail=[](int n){std::cerr<<"Source rig binding "<<n<<'\n';return n;};
    auto target=test::ExtendedSkeletonFixture();
    auto source=test::PrefixHypothesis(target);
    PreparedSplinePlayback a;
    a.binding.skeletonName=source.name;a.binding.transforms=97;
    a.binding.floats=1;a.binding.floatMap={4};
    a.annotations.duration=1;a.annotations.tracks.resize(97);
    a.clip.duration=1;a.clip.frames=2;a.clip.maxFrames=2;
    DecodedPoseClip block;block.duration=1;block.tracks.resize(97);
    block.tracks[96].reference.translation={900,0,0};
    DecodedCurve c;c.degree=1;c.knots={0,0,1,1};c.controls={0,2};
    block.floats.push_back(c);a.clip.blocks.push_back(block);
    if(ResolveSourceSkeletonBinding(a,source,target,false)||
       ResolveSourceSkeletonBinding(a,target,target,true))return fail(1);
    // Source-order confirmation is synthetic in this test, not proof
    // of the real 97-track asset's origin.
    std::swap(target.floatNames[4],target.floatNames[7]);
    auto b=ResolveSourceSkeletonBinding(a,source,target,true);
    if(!b||b->transformMap.size()!=97||b->transformMap.back()!=96||
       b->floatMap!=std::vector<std::uint16_t>{7})return fail(2);
    auto pose=SampleBoundSplinePose(a.clip,*b,.5,target.reference,target.referenceFloats,target.name,false);
    if(!pose||pose->transforms.size()!=116||
       pose->transforms[96].translation!=Vec3{900,0,0}||
       pose->transforms[115].translation!=target.reference[115].translation||
       pose->floats[7]!=1||pose->floats[4]!=target.referenceFloats[4])return fail(3);
    a.annotations.tracks[96].name=source.boneNames[95];
    if(ResolveSourceSkeletonBinding(a,source,target,true))return fail(4);
    a.annotations.tracks[96].name.clear();
    auto invalid=target;invalid.parents[96]=94;
    if(ResolveSourceSkeletonBinding(a,source,invalid,true))return fail(5);
    invalid=target;invalid.floatNames[7]="unknown";
    if(ResolveSourceSkeletonBinding(a,source,invalid,true))return fail(6);
    a.binding.floatMap={8};
    if(ResolveSourceSkeletonBinding(a,source,target,true))return fail(7);
    a.binding.floatMap={4};a.binding.blend=1;
    if(ResolveSourceSkeletonBinding(a,source,target,true))return fail(8);
    a.binding.blend=0;a.binding.transforms=2;a.binding.transformMap={96,0};
    a.annotations.tracks.resize(2);
    b=ResolveSourceSkeletonBinding(a,source,target,true);
    if(!b||b->transformMap!=std::vector<std::uint16_t>{96,0})return fail(9);
    a.binding.transformMap={96,96};
    if(ResolveSourceSkeletonBinding(a,source,target,true))return fail(10);
    std::cout<<"PASS source-rig binding: explicit provenance gate, hierarchy and float remapping, unnamed rejection without provenance\n";
    return 0;
}
