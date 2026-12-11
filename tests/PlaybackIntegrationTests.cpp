#include "IndependentPlaybackSession.h"
#include "AdditionalIds.h"
#include "fixtures/ExtendedSkeletonFixture.h"
#include <iostream>
#include <limits>

int main(){
    using namespace ale;
    auto fail=[](int n){std::cerr<<"Portable playback integration "<<n<<'\n';return n;};
    auto target=test::ExtendedSkeletonFixture();
    auto asset=std::make_shared<PreparedSplinePlayback>();
    asset->clip.duration=2;asset->clip.frames=5;asset->clip.maxFrames=3;
    for(unsigned i=0;i<2;++i){
        DecodedPoseClip block;block.duration=2;block.tracks.resize(2);
        DecodedCurve c;c.degree=1;c.knots={0,0,2,2};
        c.controls={double(i*2),double(i*2+2)};
        block.tracks[0].translation[0]=c;
        block.tracks[1].reference.translation={7,8,9};
        block.floats.push_back(c);
        asset->clip.blocks.push_back(std::move(block));
    }
    asset->binding.skeletonName=target.name;
    asset->binding.transforms=2;asset->binding.floats=1;
    asset->binding.floatMap={4};
    asset->annotations.duration=2;
    asset->annotations.tracks={{target.boneNames[0],{{2,"end"},{0,"start"},{.5,"hit"},{3,"outside"}}},
        {target.boneNames[115],{{1,"middle"}}}};
    asset->annotations.eventCount=5;asset->annotations.outsideDuration=1;
    asset->motion.emplace();asset->motion->track.duration=2;
    asset->motion->track.samples={{{0,0,0},0},{{4,0,0},1}};
    constexpr std::uint64_t generation=7;
    constexpr std::uint32_t capacity=2000000;
    auto first=AdditionalIds::fromOrdinal(0,capacity);
    auto high=AdditionalIds::fromOrdinal(1500000,capacity);
    if(!first||!high||*first!=65536||*high<=1000000)return fail(1);
    IndependentRegistry<PreparedSplinePlayback> registry(generation,AdditionalIds::first+capacity);
    auto unnamed=std::make_shared<PreparedSplinePlayback>(*asset);
    unnamed->annotations.tracks[1].name.clear();
    auto wrong=AdditionalIds::fromOrdinal(1,capacity);
    if(!wrong||!registry.insert(generation,*first,asset)||
       !registry.insert(generation,*high,asset)||
       !registry.insert(generation,*wrong,unnamed))return fail(2);
    if(IndependentPlaybackSession::open(registry,generation,*wrong,target,true)||
       IndependentPlaybackSession::open(registry,generation+1,*first,target,true)||
       IndependentPlaybackSession::open(registry,generation,65535,target,true))return fail(3);
    auto a=IndependentPlaybackSession::open(registry,generation,*first,target,true);
    auto b=IndependentPlaybackSession::open(registry,generation,*high,target,true);
    auto c=IndependentPlaybackSession::open(registry,generation,*first,target,false);
    if(!a||!b||!c)return fail(4);
    // Registry leases survive cache removal, without native slot use.
    std::weak_ptr<const PreparedSplinePlayback> lease=asset;
    asset.reset();unnamed.reset();
    if(!registry.erase(generation,*first)||registry.acquire(generation,*first))return fail(5);
    registry.retire();
    if(lease.expired()||IndependentPlaybackSession::open(registry,generation,*high,target,true))return fail(6);
    // Same elapsed time, one step vs nine smaller steps: pose, event order,
    // and raw reference-frame deltas agree, including loop boundaries.
    auto one=a->tick(4.5);
    if(!one||one->loops!=2||one->time!=.5||one->finished||
       one->pose.transforms.size()!=116||one->pose.transforms[0].translation[0]!=1||
       one->pose.transforms[115].translation!=Vec3{7,8,9}||
       one->pose.transforms[96].translation!=target.reference[96].translation||
       one->pose.floats.size()!=8||one->pose.floats[4]!=1||
       one->pose.floats[7]!=target.referenceFloats[7]||
       !one->rawMotionDelta||one->rawMotionDelta->translation[0]!=9)return fail(7);
    std::vector<std::string> events;double dx=0,yaw=0;
    std::optional<SplinePlaybackStep> step;
    unsigned loops=0;
    for(unsigned i=0;i<9;++i){
        step=b->tick(.5);
        if(!step||!step->rawMotionDelta)return fail(8);
        loops+=step->loops;dx+=step->rawMotionDelta->translation[0];yaw+=step->rawMotionDelta->yaw;
        for(const auto& event:step->events)events.push_back(event.name);
    }
    const std::vector<std::string> expected={"hit","middle","end","start","hit","middle","end","start","hit"};
    std::vector<std::string> oneEvents;
    for(const auto& event:one->events)oneEvents.push_back(event.name);
    if(events!=expected||oneEvents!=expected||loops!=2||b->time()!=a->time()||
       dx!=one->rawMotionDelta->translation[0]||yaw!=one->rawMotionDelta->yaw||
       !step||step->pose.transforms[0].translation!=one->pose.transforms[0].translation||
       step->pose.floats!=one->pose.floats)return fail(9);
    if(a->tick(-1)||a->tick(std::numeric_limits<double>::quiet_NaN())||
       a->tick(130)||a->time()!=.5||a->finished())return fail(10);
    if(c->time()!=0||c->finished())return fail(11);
    auto done=c->tick(3);
    if(!done||!done->finished||done->time!=2||done->loops||
       !done->rawMotionDelta||done->rawMotionDelta->translation[0]!=4)return fail(12);
    done=c->tick(1);
    if(!done||!c->finished()||!done->events.empty()||
       !done->rawMotionDelta||done->rawMotionDelta->translation[0]!=0)return fail(13);
    a.reset();b.reset();if(lease.expired())return fail(14);
    c.reset();if(!lease.expired())return fail(15);
    std::cout<<"PASS independent registry-to-playback sessions, 97/116 fixture topology, loop partition, events, raw motion and leases\n";
    return 0;
}
