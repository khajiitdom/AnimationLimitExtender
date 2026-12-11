#pragma once
#include "IndependentRegistry.h"
#include "SourceSkeletonBinding.h"
#include "PlaybackFrame.h"
#include <utility>

namespace ale {
// Private portable playback only. Each session owns its clock, target
// snapshot, and binding; immutable decoded assets may be shared.
// Registry retirement prevents new acquisitions, not existing private leases.
// Engine graph invalidation must explicitly discard its sessions.
class IndependentPlaybackSession {
    std::shared_ptr<const PreparedSplinePlayback> asset_;
    SkeletonData target_;
    SplinePoseBinding binding_;
    double time_=0;
    bool looping_=false,finished_=false;
    friend class PlaybackSessionTable;
    std::optional<SplinePlaybackStep> preview(double elapsed)const{
        if(!asset_)return {};
        return AdvanceSplinePlayback(asset_->clip,asset_->annotations,
            asset_->motion?&*asset_->motion:nullptr,time_,elapsed,looping_,
            &binding_,&target_,true);
    }
    std::optional<PlaybackFrame> prepareFrame(double elapsed)const{
        auto step=preview(elapsed);
        if(!step)return {};
        return MakePlaybackFrame(*step,binding_,target_);
    }
    void accept(double time,bool finished)noexcept{time_=time;finished_=finished;}
    IndependentPlaybackSession(std::shared_ptr<const PreparedSplinePlayback> asset,
        SkeletonData target,SplinePoseBinding binding,bool looping):
        asset_(std::move(asset)),target_(std::move(target)),
        binding_(std::move(binding)),looping_(looping){}
public:
    IndependentPlaybackSession(const IndependentPlaybackSession&)=delete;
    IndependentPlaybackSession& operator=(const IndependentPlaybackSession&)=delete;
    IndependentPlaybackSession(IndependentPlaybackSession&&)=default;
    IndependentPlaybackSession& operator=(IndependentPlaybackSession&&)=default;
    static std::optional<IndependentPlaybackSession> open(
        const IndependentRegistry<PreparedSplinePlayback>& registry,
        std::uint64_t generation,std::uint32_t id,const SkeletonData& target,bool looping){
        auto asset=registry.acquire(generation,id);
        if(!asset||!ValidateSkeletonSnapshot(target)||
           CheckSkeletonEvidence(*asset,target)!=SkeletonEvidence::Matched)return {};
        auto binding=asset->binding;
        if(binding.transformMap.empty()&&binding.transforms<target.reference.size()){
            auto map=ResolveNamedSubsetMap(*asset,target);
            if(!map)return {};
            binding.transformMap=std::move(*map);
        }
        // Materialize identity only after the named evidence check, so
        // downstream sparse output never has to infer a transform map.
        if(binding.transformMap.empty())
            for(std::size_t i=0;i<binding.transforms;++i)
                binding.transformMap.push_back(static_cast<std::uint16_t>(i));
        // Verify initial pose/float compatibility before accepting the lease.
        if(!SampleBoundSplinePose(asset->clip,binding,0,target.reference,
            target.referenceFloats,target.name,true))return {};
        return IndependentPlaybackSession(std::move(asset),target,std::move(binding),looping);
    }
    // Offline only: assertion of actual export-rig provenance remains
    // the caller's responsibility. No fallback from a failed named binding.
    static std::optional<IndependentPlaybackSession> openWithSourceRig(
        const IndependentRegistry<PreparedSplinePlayback>& registry,
        std::uint64_t generation,std::uint32_t id,const SkeletonData& source,
        const SkeletonData& target,bool sourceOrderExternallyConfirmed,bool looping){
        auto asset=registry.acquire(generation,id);
        if(!asset)return {};
        auto binding=ResolveSourceSkeletonBinding(*asset,source,target,sourceOrderExternallyConfirmed);
        if(!binding||!SampleBoundSplinePose(asset->clip,*binding,0,target.reference,
            target.referenceFloats,target.name,false))return {};
        return IndependentPlaybackSession(std::move(asset),target,std::move(*binding),looping);
    }
    double time()const noexcept{return time_;}
    bool finished()const noexcept{return finished_;}
    std::optional<SplinePlaybackStep> tick(double elapsed){
        auto step=preview(elapsed);
        // Failed sampling never advances the session clock or emits events.
        if(!step)return {};
        accept(step->time,step->finished);
        return step;
    }
};
}
