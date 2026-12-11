#include "PlaybackSessionTable.h"
#include "AdditionalIds.h"
#include "fixtures/ExtendedSkeletonFixture.h"
#include <iostream>

int main(){
    using namespace ale;
    auto fail=[](int n){std::cerr<<"Playback adapter contract "<<n<<'\n';return n;};
    const auto target=test::ExtendedSkeletonFixture();
    auto asset=std::make_shared<PreparedSplinePlayback>();
    asset->binding.skeletonName=target.name;asset->binding.transforms=2;
    asset->binding.floats=1;asset->binding.floatMap={7};
    asset->annotations.duration=1;
    asset->annotations.tracks={{target.boneNames[0],{{.5,"hit"}}},{target.boneNames[115],{}}};
    asset->annotations.eventCount=1;
    asset->clip.duration=1;asset->clip.frames=2;asset->clip.maxFrames=2;
    DecodedPoseClip block;block.duration=1;block.tracks.resize(2);
    DecodedCurve c;c.degree=1;c.knots={0,0,1,1};c.controls={0,2};
    block.tracks[0].translation[0]=c;
    block.tracks[1].reference.translation={4,5,6};
    block.floats.push_back(c);asset->clip.blocks.push_back(block);
    asset->motion.emplace();asset->motion->track.duration=1;
    asset->motion->track.samples={{{0,0,0},0},{{2,0,0},1}};
    constexpr auto id=AdditionalIds::first+1500000u;
    IndependentRegistry<PreparedSplinePlayback> registry(1,AdditionalIds::first+2000000u);
    if(!registry.insert(1,id,asset))return fail(1);
    auto open=[&](std::uint32_t i){return IndependentPlaybackSession::open(registry,1,i,target,true);};
    PlaybackSessionTable table;
    auto session=open(id);if(!session)return fail(2);
    auto ticket=table.attach({1,1,1},std::move(*session));
    if(!ticket)return fail(3);
    auto first=table.prepare(*ticket,.5);
    if(!first||first->frame->time!=.5||first->frame->bones.size()!=2||
       first->frame->bones[0].index!=0||first->frame->bones[1].index!=115||
       first->frame->bones[0].translation[0]!=1||
       first->frame->bones[1].translation!=std::array<float,3>{4,5,6}||
       first->frame->floats.size()!=1||first->frame->floats[0].index!=7||
       first->frame->floats[0].value!=1||first->frame->projectedEvents.size()!=1||
       !first->frame->rawMotionDelta||first->frame->rawMotionDelta->translation[0]!=1)return fail(4);
    if(table.prepare(*ticket,.5)||table.tick(*ticket,.5))return fail(5);
    if(!table.acknowledge(*first,false)||table.acknowledge(*first,true))return fail(6);
    auto retry=table.prepare(*ticket,.5);
    if(!retry||retry->revision==first->revision||retry->frame->time!=.5||
       retry->frame->projectedEvents.size()!=1||table.acknowledge(*first,true))return fail(7);
    auto forged=*retry;forged.frame=std::make_shared<const PlaybackFrame>(*retry->frame);
    if(table.acknowledge(forged,true)||!table.acknowledge(*retry,true)||
       table.acknowledge(*retry,true))return fail(8);
    auto next=table.prepare(*ticket,.25);
    if(!next||next->frame->time!=.75||!next->frame->projectedEvents.empty())return fail(9);
    if(table.invalidateGraph(1,1)!=1||table.acknowledge(*next,true)||
       table.prepare(*ticket,.5))return fail(10);
    auto reopened=open(id);if(!reopened)return fail(11);
    auto newTicket=table.attach({1,1,1},std::move(*reopened));
    if(!newTicket||table.acknowledge(*next,true))return fail(12);
    auto staged=table.prepare(*newTicket,.5);if(!staged)return fail(13);
    table.clear();
    if(table.acknowledge(*staged,true)||table.size())return fail(14);
    // Finite double data can still exceed native-width float range.
    auto wide=std::make_shared<PreparedSplinePlayback>(*asset);
    wide->clip.blocks[0].tracks[0].translation[0]->controls={0,1e100};
    if(!registry.insert(1,id+1,wide))return fail(15);
    auto tooWide=open(id+1);if(!tooWide)return fail(16);
    auto t=table.attach({2,1,1},std::move(*tooWide));
    if(!t||table.prepare(*t,.5))return fail(17);
    auto zero=table.prepare(*t,0);
    if(!zero||zero->frame->time!=0||!table.acknowledge(*zero,true))return fail(18);
    std::cout<<"PASS sparse float-width frames, rollback, single acknowledgement, stale frame rejection\n";
    return 0;
}
