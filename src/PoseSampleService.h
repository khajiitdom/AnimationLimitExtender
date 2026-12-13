#pragma once
#include "ALEPoseAPI.h"
#include "SourceSkeletonBinding.h"
#include "PlaybackFrame.h"
#include "RigIdentityEvidence.h"
#include <mutex>
#include <limits>
namespace ale {
// Small bounded private service. No engine objects or graph state.
// A handle is scoped to this service instance and never reused.
// The consumer must separately establish engine lifetime and semantics.
class PoseSampleService {
    struct Entry {
        PreparedSplinePlayback asset;
        SkeletonData target;
        SplinePoseBinding binding;
    };
    std::mutex mutex_;
    std::map<std::uint64_t,Entry> entries_;
    std::uint64_t next_=1;
    static constexpr std::size_t maxSessions=4;
public:
    std::uint32_t openPrepared(std::uint32_t id,PreparedSplinePlayback asset,
        SkeletonData source,SkeletonData target,bool confirmed,ALEPoseInfoV1& info){
        info={};
        if(id<65536||!confirmed||!ValidateSkeletonSnapshot(source)||
           !ValidateSkeletonSnapshot(target)||!UniqueRigNames(source)||!UniqueRigNames(target)||
           source.reference.size()>512||target.reference.size()>512||
           !std::isfinite(asset.clip.duration)||asset.clip.duration<=0)
            return ALE_POSE_INVALID_V1;
        auto binding=ResolveSourceSkeletonBinding(asset,source,target,confirmed);
        if(!binding||!SampleBoundSplinePose(asset.clip,*binding,0,target.reference,
            target.referenceFloats,target.name,false))return ALE_POSE_UNSUPPORTED_V1;
        std::lock_guard lock(mutex_);
        if(entries_.size()>=maxSessions||next_==(std::numeric_limits<std::uint64_t>::max)())
            return ALE_POSE_BUSY_V1;
        const auto handle=next_++;
        const auto duration=asset.clip.duration;
        const auto count=static_cast<std::uint32_t>(binding->transformMap.size());
        entries_.emplace(handle,Entry{std::move(asset),std::move(target),std::move(*binding)});
        info={handle,duration,id,count};return ALE_POSE_OK_V1;
    }
    std::uint32_t open(std::uint32_t id,const unsigned char* animation,std::uint32_t animationSize,
        const unsigned char* source,std::uint32_t sourceSize,const unsigned char* target,
        std::uint32_t targetSize,std::uint32_t confirmed,ALEPoseInfoV1* info)noexcept{
        if(!info)return ALE_POSE_INVALID_V1;
        *info={};
        auto valid=[](const unsigned char* p,std::uint32_t n){return p&&n>=64&&n<=PackMax;};
        if(id<65536||confirmed!=1||!valid(animation,animationSize)||!valid(source,sourceSize)||
           !valid(target,targetSize))return ALE_POSE_INVALID_V1;
        try{
            std::vector<unsigned char> a(animation,animation+animationSize),
                s(source,source+sourceSize),t(target,target+targetSize);
            auto src=ReadSkeleton(s,InspectPack(s,true));
            auto dst=ReadSkeleton(t,InspectPack(t,true));
            auto view=InspectPack(a,true);
            auto pack=RelocatePack(a,view);
            auto asset=PrepareSplinePlayback(a,view,pack);
            if(!src||!dst||!asset)return ALE_POSE_UNSUPPORTED_V1;
            return openPrepared(id,std::move(*asset),std::move(*src),std::move(*dst),true,*info);
        }catch(...){return ALE_POSE_INTERNAL_V1;}
    }
    std::uint32_t sample(std::uint64_t handle,double seconds,ALEPoseBoneV1* bones,
        std::uint32_t capacity,std::uint32_t* count)noexcept{
        if(!count)return ALE_POSE_INVALID_V1;
        *count=0;
        if(!std::isfinite(seconds)||seconds<0||(!bones&&capacity))return ALE_POSE_INVALID_V1;
        try{
            std::lock_guard lock(mutex_);
            const auto it=entries_.find(handle);
            if(it==entries_.end())return ALE_POSE_STALE_V1;
            const auto& e=it->second;
            if(seconds>e.asset.clip.duration)return ALE_POSE_INVALID_V1;
            const auto n=static_cast<std::uint32_t>(e.binding.transformMap.size());
            if(capacity<n){*count=n;return ALE_POSE_BUFFER_SMALL_V1;}
            auto pose=SampleBoundSplinePose(e.asset.clip,e.binding,seconds,e.target.reference,
                e.target.referenceFloats,e.target.name,false);
            if(!pose)return ALE_POSE_UNSUPPORTED_V1;
            SplinePlaybackStep step;step.time=seconds;step.pose=std::move(*pose);
            auto frame=MakePlaybackFrame(step,e.binding,e.target);
            if(!frame||frame->bones.size()!=n)return ALE_POSE_UNSUPPORTED_V1;
            for(std::size_t i=0;i<n;++i){
                const auto& b=frame->bones[i];
                ALEPoseBoneV1 out{};out.index=b.index;
                std::copy(b.translation.begin(),b.translation.end(),out.translation);
                std::copy(b.rotation.begin(),b.rotation.end(),out.rotation);
                std::copy(b.scale.begin(),b.scale.end(),out.scale);
                bones[i]=out;
            }
            *count=n;return ALE_POSE_OK_V1;
        }catch(...){return ALE_POSE_INTERNAL_V1;}
    }
    std::uint32_t close(std::uint64_t handle)noexcept{
        try{std::lock_guard lock(mutex_);return entries_.erase(handle)?
            ALE_POSE_OK_V1:ALE_POSE_STALE_V1;}
        catch(...){return ALE_POSE_INTERNAL_V1;}
    }
};
}
