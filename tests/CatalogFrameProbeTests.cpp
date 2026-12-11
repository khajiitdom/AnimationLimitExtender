#include "CatalogFrameProbe.h"
#include "fixtures/ExtendedSkeletonFixture.h"
#include <iostream>
int main(){
    using namespace ale;
    auto fail=[](int n){std::cerr<<"Catalog frame probe "<<n<<'\n';return n;};
    constexpr auto cap=2000000u,id=AdditionalIds::first+1500000u;
    auto candidates=CatalogFrameCandidates(cap,id);
    if(candidates.size()>17||candidates.front()!=id||
       candidates.back()!=AdditionalIds::first+cap-1)return fail(1);
    if(CatalogFrameCandidates(0,id).size()||
       CatalogFrameCandidates(3,65537).size()!=3)return fail(2);
    auto boundary=CatalogFrameCandidates(AdditionalIds::maxCapacity,65536);
    if(boundary.empty()||boundary.back()!=AdditionalIds::first+AdditionalIds::maxCapacity-1)return fail(3);
    auto target=test::ExtendedSkeletonFixture();
    auto asset=std::make_shared<PreparedSplinePlayback>();
    asset->binding.skeletonName=target.name;asset->binding.transforms=2;
    asset->binding.floats=1;asset->binding.floatMap={7};
    asset->annotations.duration=1;
    asset->annotations.tracks={{target.boneNames[0],{{.5,"hit"}}},{target.boneNames[115],{}}};
    asset->annotations.eventCount=1;
    asset->clip.duration=1;asset->clip.frames=2;asset->clip.maxFrames=2;
    DecodedPoseClip b;b.duration=1;b.tracks.resize(2);
    DecodedCurve c;c.knots={0,1};c.controls={1};b.floats.push_back(c);
    asset->clip.blocks.push_back(b);
    auto good=ProbeCatalogFrames(asset,cap,id,target);
    if(good.status!=CatalogFrameStatus::Passed||good.bones!=2||good.floats!=1||
       good.samples!=2||good.events!=1||good.motion)return fail(4);
    if(ProbeCatalogFrames(asset,cap,65535,target).status!=CatalogFrameStatus::InvalidIdentity)return fail(5);
    auto unnamed=std::make_shared<PreparedSplinePlayback>(*asset);
    unnamed->annotations.tracks[1].name.clear();
    if(ProbeCatalogFrames(unnamed,cap,id,target).status!=CatalogFrameStatus::MappingRejected)return fail(6);
    auto wide=std::make_shared<PreparedSplinePlayback>(*asset);
    DecodedCurve huge;huge.degree=1;huge.knots={0,0,1,1};huge.controls={0,1e100};
    wide->clip.blocks[0].tracks[0].translation[0]=huge;
    if(ProbeCatalogFrames(wide,cap,id,target).status!=CatalogFrameStatus::FrameRejected)return fail(7);
    std::cout<<"PASS bounded catalog candidates, private frame dry run, mapping gate and invalidation\n";
    return 0;
}
