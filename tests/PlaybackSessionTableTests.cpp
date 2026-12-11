#include "PlaybackSessionTable.h"
#include "AdditionalIds.h"
#include "fixtures/ExtendedSkeletonFixture.h"
#include <iostream>
int main(){
    using namespace ale;
    auto fail=[](int n){std::cerr<<"Playback session lifetime "<<n<<'\n';return n;};
    auto target=test::ExtendedSkeletonFixture();
    auto source=test::PrefixHypothesis(target);
    std::swap(target.floatNames[4],target.floatNames[7]);
    auto asset=std::make_shared<PreparedSplinePlayback>();
    asset->binding.skeletonName=source.name;asset->binding.transforms=97;
    asset->binding.floats=1;asset->binding.floatMap={4};
    asset->annotations.duration=1;asset->annotations.tracks.resize(97);
    asset->annotations.tracks[0].events={{.5,"hit"}};
    asset->annotations.eventCount=1;
    asset->clip.duration=1;asset->clip.frames=2;asset->clip.maxFrames=2;
    DecodedPoseClip block;block.duration=1;block.tracks.resize(97);
    block.tracks[96].reference.translation={900,0,0};
    DecodedCurve curve;curve.degree=1;curve.knots={0,0,1,1};curve.controls={0,2};
    block.floats.push_back(curve);asset->clip.blocks.push_back(block);
    constexpr auto capacity=2000000u;
    constexpr auto id=AdditionalIds::first+1500000u;
    IndependentRegistry<PreparedSplinePlayback> registry(1,AdditionalIds::first+capacity);
    if(!registry.insert(1,id,asset))return fail(1);
    auto open=[&](){return IndependentPlaybackSession::openWithSourceRig(
        registry,1,id,source,target,true,true);};
    if(IndependentPlaybackSession::open(registry,1,id,target,true)||
       IndependentPlaybackSession::openWithSourceRig(registry,1,id,source,target,false,true)||
       IndependentPlaybackSession::openWithSourceRig(registry,2,id,source,target,true,true))return fail(2);
    PlaybackSessionTable table;
    auto a=open(),b=open(),c=open(),d=open();
    if(!a||!b||!c||!d)return fail(3);
    auto ta=table.attach({10,1,1},std::move(*a));
    auto tb=table.attach({10,1,2},std::move(*b));
    auto tc=table.attach({20,1,1},std::move(*c));
    if(!ta||!tb||!tc||table.size()!=3||
       table.attach({10,1,1},std::move(*d)))return fail(4);
    auto step=table.tick(*ta,.5);
    if(!step||step->time!=.5||step->events.size()!=1||
       step->pose.transforms[96].translation!=Vec3{900,0,0}||
       step->pose.floats[7]!=1)return fail(5);
    step=table.tick(*tb,.25);
    if(!step||step->time!=.25||!step->events.empty()||step->pose.floats[7]!=.5)return fail(6);
    if(table.invalidateGraph(10,1)!=2||table.size()!=1||
       table.tick(*ta,.5)||table.tick(*tb,.5)||table.detach(*ta))return fail(7);
    step=table.tick(*tc,.25);
    if(!step||step->time!=.25)return fail(8);
    auto e=open();if(!e)return fail(9);
    auto te=table.attach({10,2,1},std::move(*e));
    if(!te||table.invalidateGraph(10,1)!=0||table.size()!=2)return fail(10);
    table.clear();
    if(table.size()||table.tick(*te,.5)||table.tick(*tc,.5))return fail(11);
    auto g=open();if(!g)return fail(12);
    auto tg=table.attach({10,2,1},std::move(*g));
    if(!tg||tg->serial==te->serial||table.tick(*te,.5)||table.detach(*te))return fail(13);
    std::weak_ptr<const PreparedSplinePlayback> lease=asset;
    asset.reset();registry.retire();
    if(lease.expired()||open()||!table.tick(*tg,.5))return fail(14);
    if(!table.detach(*tg)||!lease.expired()||table.size())return fail(15);
    std::cout<<"PASS portable source-rig session ownership: multiple actors/clips, graph invalidation, stale tickets, reload and retirement\n";
    return 0;
}
