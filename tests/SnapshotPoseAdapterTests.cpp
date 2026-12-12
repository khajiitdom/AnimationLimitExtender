#include "SnapshotPoseAdapter.h"
#include "fixtures/ExtendedSkeletonFixture.h"
#include <iostream>
int main(){
    using namespace ale;using S=SnapshotAdapterStatus;
    auto fail=[](int n){std::cerr<<"Snapshot adapter "<<n<<'\n';return n;};
    auto target=test::ExtendedSkeletonFixture();target.lockTranslation[0]=true;target.lockTranslation[115]=true;
    std::vector<GraphPoseLanes> lanes(116);
    for(std::size_t i=0;i<lanes.size();++i)lanes[i]={float(i+100),2,3,0,0,0,0,1,1,1,1,0};
    auto graph=InspectGraphPose(target,lanes,lanes,true);
    SplineClip clip;clip.duration=1;clip.frames=2;clip.maxFrames=2;
    DecodedPoseClip block;block.duration=1;block.tracks.resize(2);
    DecodedCurve c;c.degree=1;c.knots={0,0,1,1};c.controls={0,2};
    block.tracks[0].translation[0]=c;block.tracks[1].reference.scale={2,3,4};
    block.floats={c,c};clip.blocks={block};
    SplinePoseBinding b;b.skeletonName=target.name;b.transforms=2;b.transformMap={115,7};
    b.floats=2;b.floatMap={7,4};
    auto run=[&](bool hypothesis=false){return ProbeSnapshotAdapter(clip,b,target,graph,hypothesis);};
    auto explicitReport=run();
    if(explicitReport.status!=S::Passed||explicitReport.hypothesis||
       explicitReport.samples!=5||explicitReport.addressedBones!=2||
       explicitReport.untouchedBones!=114||explicitReport.lockedTranslations!=1||
       explicitReport.addressedFloats!=2||explicitReport.untouchedFloats!=6||
       explicitReport.baselineReferenceErrors.translation.value<=100)return fail(1);
    b.transformMap.clear();
    if(run().status!=S::MappingRejected)return fail(2);
    b.transforms=97;clip.blocks[0].tracks.resize(97);
    auto partial=run(true);
    if(partial.status!=S::Passed||!partial.hypothesis||partial.untouchedBones!=19||
       partial.lockedTranslations!=1||!b.transformMap.empty())return fail(3);
    b.transforms=242;clip.blocks[0].tracks.resize(242);
    if(run(true).status!=S::MappingRejected)return fail(4);
    b.transforms=97;clip.blocks[0].tracks.resize(97);b.blend=1;
    if(run(true).status!=S::MappingRejected)return fail(5);
    b.blend=0;b.floatMap={7,8};
    if(run(true).status!=S::MappingRejected)return fail(6);
    b.floatMap={7,4};graph.status=GraphPoseStatus::Unstable;
    if(run(true).status!=S::SnapshotUnavailable)return fail(7);
    graph=InspectGraphPose(target,lanes,lanes,true);
    graph.bones[0].rotation={0,0,0,0};
    if(run(true).status!=S::InvalidBaseline)return fail(8);
    graph=InspectGraphPose(target,lanes,lanes,true);
    clip.blocks[0].tracks[96].reference.translation[0]=1e100;
    if(run(true).status!=S::FrameRejected)return fail(9);
    std::cout<<"PASS copied graph baseline adapter, non-prefix and explicit hypothesis gates, untouched channels, local lock policy and invalid input rejection\n";
    return 0;
}
