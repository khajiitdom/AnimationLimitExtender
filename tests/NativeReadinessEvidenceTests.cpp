#include "NativeReadinessEvidence.h"
#include "fixtures/ExtendedSkeletonFixture.h"
#include <iostream>
int main(){
    using namespace ale;
    auto fail=[](int n){std::cerr<<"Native readiness evidence "<<n<<'\n';return n;};
    const std::vector<std::uint8_t> weights={0,1,128,254,255,255};
    auto w=InspectControlWeights(weights,6,true);
    if(!w.valid||w.zero!=1||w.partial!=3||w.full!=2||
       InspectControlWeights(weights,5,true).valid||
       InspectControlWeights(weights,6,false).valid)return fail(1);
    if(!InspectControlWeights({},0,true).valid||
       DescribeBlend(0)!=BlendEvidence::Normal||DescribeBlend(1)!=BlendEvidence::Additive||
       DescribeBlend(2)!=BlendEvidence::Unknown)return fail(2);
    SnapshotLifetime a{1,2,3,4,16,116,0,116},b=a;
    if(!StableSnapshotLifetime(a,b))return fail(3);
    b.skeleton=5;if(StableSnapshotLifetime(a,b))return fail(4);
    b=a;b.lod=1;if(StableSnapshotLifetime(a,b))return fail(5);
    b=a;b.pose=32;if(StableSnapshotLifetime(a,b))return fail(6);
    b=a;b.behavior=7;if(StableSnapshotLifetime(a,b))return fail(7);
    auto target=test::ExtendedSkeletonFixture();target.lockTranslation[115]=true;
    std::vector<GraphPoseLanes> lanes(116);
    for(std::size_t i=0;i<lanes.size();++i)lanes[i]={float(i),0,0,0,0,0,0,1,1,1,1,0};
    auto graph=InspectGraphPose(target,lanes,lanes,true);
    SplineClip clip;clip.duration=1;clip.frames=2;clip.maxFrames=2;
    DecodedPoseClip block;block.duration=1;block.tracks.resize(2);
    block.tracks[0].reference.translation={110,0,0};
    block.tracks[1].reference.translation={7,0,0};
    clip.blocks={block};
    SplinePoseBinding binding;binding.skeletonName=target.name;binding.transforms=2;binding.transformMap={115,7};
    auto adapter=ProbeSnapshotAdapter(clip,binding,target,graph,false);
    auto compare=[&](){return CompareIndexedBaseline(clip,binding,target,graph,adapter);};
    auto e=compare();
    if(!e.compared||e.hypothesis||e.comparedBones!=2||e.lockedBones!=1||
       e.deltas.translation.value!=5||e.deltas.translation.track!=0)return fail(8);
    binding.transformMap.clear();
    if(compare().compared)return fail(9);
    adapter=ProbeSnapshotAdapter(clip,binding,target,graph,true);
    e=compare();
    if(!e.compared||!e.hypothesis||e.deltas.translation.value!=110)return fail(10);
    graph.status=GraphPoseStatus::Unstable;
    if(compare().compared)return fail(11);
    std::cout<<"PASS control weight categories, blend classification, snapshot identity and unsynchronized indexed deltas; no mapping authorization\n";
    return 0;
}
