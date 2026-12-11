#include "NamedSkeletonPlayback.h"
#include "fixtures/ExtendedSkeletonFixture.h"
#include <iostream>
int main(){
    using namespace ale;
    auto fail=[](int n){std::cerr<<"Skeleton mapping regression "<<n<<'\n';return n;};
    const auto target=test::ExtendedSkeletonFixture();
    const auto prefix=test::PrefixHypothesis(target);
    if(!ValidateSkeletonSnapshot(target)||!ValidateSkeletonSnapshot(prefix)||
       target.reference.size()!=116||prefix.reference.size()!=97||
       target.floatNames.size()!=8)return fail(1);
    auto map=CompareSkeletonHierarchy(prefix,target);
    if(!map||map->size()!=97)return fail(2);
    for(std::size_t i=0;i<map->size();++i)if((*map)[i]!=i)return fail(3);
    PreparedSplinePlayback a;
    a.clip.duration=1;a.clip.frames=2;a.clip.maxFrames=2;
    DecodedPoseClip block;block.duration=1;block.tracks.resize(97);
    for(std::size_t i=0;i<97;++i)block.tracks[i].reference.translation={1000.+double(i),0,0};
    a.clip.blocks.push_back(block);
    a.binding.skeletonName=target.name;a.binding.transforms=97;
    a.annotations.duration=1;a.annotations.tracks.resize(97);
    // Real runtime case has no names; even a perfect candidate prefix does
    // not authorize playback, with either target or hypothetical source.
    if(CheckSkeletonEvidence(a,target)!=SkeletonEvidence::ShapeMismatch||
       CheckSkeletonEvidence(a,prefix)!=SkeletonEvidence::MissingNames||
       AdvanceNamedSkeletonPlayback(a,target,0,.5,false)||
       AdvanceNamedSkeletonPlayback(a,prefix,0,.5,false))return fail(4);
    // A complete set of exact names can support a portable subset mapping.
    // Replace the last source track with a later bone to test non-prefix.
    for(std::size_t i=0;i<97;++i)a.annotations.tracks[i].name=prefix.boneNames[i];
    a.annotations.tracks[96].name=target.boneNames[115];
    map=ResolveNamedSubsetMap(a,target);
    if(!map||map->size()!=97||map->back()!=115||
       CheckSkeletonEvidence(a,target)!=SkeletonEvidence::Matched)return fail(5);
    auto pose=AdvanceNamedSkeletonPlayback(a,target,0,.5,false);
    if(!pose||pose->pose.transforms.size()!=116||
       pose->pose.transforms[115].translation!=Vec3{1096,0,0}||
       pose->pose.transforms[96].translation!=target.reference[96].translation||
       pose->pose.transforms[0].translation!=Vec3{1000,0,0}||
       pose->pose.floats!=target.referenceFloats||
       !a.binding.transformMap.empty())return fail(6);
    a.annotations.tracks[96].name.clear();
    if(ResolveNamedSubsetMap(a,target)||AdvanceNamedSkeletonPlayback(a,target,0,.5,false))return fail(7);
    a.annotations.tracks[96].name=a.annotations.tracks[0].name;
    if(ResolveNamedSubsetMap(a,target)||AdvanceNamedSkeletonPlayback(a,target,0,.5,false))return fail(8);
    a.annotations.tracks[96].name="Unknown";
    if(ResolveNamedSubsetMap(a,target)||AdvanceNamedSkeletonPlayback(a,target,0,.5,false))return fail(9);
    a.annotations.tracks[96].name=target.boneNames[115];
    auto invalid=target;invalid.boneNames[114]=invalid.boneNames[115];
    if(ResolveNamedSubsetMap(a,invalid)||AdvanceNamedSkeletonPlayback(a,invalid,0,.5,false))return fail(10);
    invalid=target;invalid.parents[115]=115;
    if(ResolveNamedSubsetMap(a,invalid))return fail(11);
    // Explicit maps must still agree with annotation names; no fallback.
    a.binding.transformMap=*map;a.binding.transformMap[96]=96;
    if(CheckSkeletonEvidence(a,target)!=SkeletonEvidence::OrderMismatch||
       AdvanceNamedSkeletonPlayback(a,target,0,.5,false))return fail(12);
    a.binding.transformMap.clear();
    a.binding.skeletonName="Different";
    if(ResolveNamedSubsetMap(a,target)||AdvanceNamedSkeletonPlayback(a,target,0,.5,false))return fail(13);
    std::cout<<"PASS 97/116 mapping regression; unnamed subset rejected, named non-prefix mapped privately\n";
    return 0;
}
