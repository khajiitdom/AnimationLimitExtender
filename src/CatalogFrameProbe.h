#pragma once
#include "PlaybackSessionTable.h"
#include "AdditionalIds.h"
namespace ale {
// Bounded diagnostic sample, not a cap or a complete inventory scan.
// Cover the first eight ordinals and up to eight dispersed ordinals.
inline std::vector<AdditionalIds::Id> CatalogFrameCandidates(
    AdditionalIds::Id capacity,AdditionalIds::Id primary){
    std::vector<AdditionalIds::Id> out;
    auto add=[&](std::uint64_t n){
        auto id=AdditionalIds::fromOrdinal(n,capacity);
        if(id&&std::find(out.begin(),out.end(),*id)==out.end())out.push_back(*id);
    };
    if(auto n=AdditionalIds::ordinal(primary,capacity))add(*n);
    for(unsigned i=0;i<8;++i)add(i);
    if(capacity)
        for(unsigned i=1;i<=8;++i)add(std::uint64_t(capacity-1)*i/8);
    return out;
}
enum class CatalogFrameStatus { InvalidIdentity, MappingRejected, FrameRejected, Passed };
struct CatalogFrameReport {
    CatalogFrameStatus status=CatalogFrameStatus::InvalidIdentity;
    std::size_t bones=0,floats=0,events=0;
    unsigned samples=0;
    bool motion=false;
};
// Local, synchronous dry run. The actor/graph/clip keys here are synthetic
// identifiers, never real graph handles or authorization for engine writes.
inline CatalogFrameReport ProbeCatalogFrames(
    std::shared_ptr<const PreparedSplinePlayback> asset,
    AdditionalIds::Id capacity,AdditionalIds::Id id,const SkeletonData& target){
    CatalogFrameReport out;
    if(!asset||!AdditionalIds::ordinal(id,capacity))return out;
    IndependentRegistry<PreparedSplinePlayback> registry(1,AdditionalIds::first+capacity);
    if(!registry.insert(1,id,asset))return out;
    auto session=IndependentPlaybackSession::open(registry,1,id,target,false);
    if(!session){out.status=CatalogFrameStatus::MappingRejected;return out;}
    out.status=CatalogFrameStatus::FrameRejected;
    PlaybackSessionTable table;
    auto ticket=table.attach({1,1,1},std::move(*session));
    if(!ticket)return out;
    const double half=asset->clip.duration*.5;
    auto a=table.prepare(*ticket,half);
    if(!a||!table.acknowledge(*a,false)||table.acknowledge(*a,true))return out;
    auto b=table.prepare(*ticket,half);
    if(!b||b->frame->time!=half||b->frame->bones.size()!=asset->binding.transforms||
       b->frame->floats.size()!=asset->binding.floats||
       !table.acknowledge(*b,true))return out;
    auto c=table.prepare(*ticket,asset->clip.duration);
    if(!c||!c->frame->finished||c->frame->time!=asset->clip.duration||
       c->frame->bones.size()!=b->frame->bones.size()||
       c->frame->floats.size()!=b->frame->floats.size()||
       !table.acknowledge(*c,true))return out;
    auto pending=table.prepare(*ticket,0);
    if(!pending||table.invalidateGraph(1,1)!=1||
       table.acknowledge(*pending,true)||table.size())return out;
    out.bones=b->frame->bones.size();out.floats=b->frame->floats.size();
    out.events=b->frame->projectedEvents.size()+c->frame->projectedEvents.size();
    out.motion=bool(b->frame->rawMotionDelta)&&bool(c->frame->rawMotionDelta);
    out.samples=2;out.status=CatalogFrameStatus::Passed;
    return out;
}
}
