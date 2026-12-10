#pragma once
#include "SplinePoseBinding.h"
#include "AnnotationRead.h"
#include "ReferenceFrameRead.h"
#include "SkeletonRead.h"
namespace ale {
// A single offline playback step, with one clock for pose and annotations.
// Motion is intentionally expressed in raw reference-frame coordinates,
// not composed world-space movement. No engine events are dispatched.
struct SplinePlaybackStep {
    double time=0;
    unsigned loops=0;
    bool finished=false;
    DecodedPoseClip::Pose pose;
    std::vector<AnimationEvent> events;
    std::optional<ReferenceFrameSample> rawMotionDelta;
};
inline std::optional<SplinePlaybackStep> AdvanceSplinePlayback(
    const SplineClip& clip,const ExtractedAnnotations& annotations,
    const ExtractedReferenceFrame* motion,double from,double elapsed,bool looping,
    const SplinePoseBinding* binding=nullptr,const SkeletonData* target=nullptr,
    bool identityOrderConfirmed=false){
    const auto duration=clip.duration;
    if(!std::isfinite(duration)||duration<=0||!std::isfinite(from)||
       !std::isfinite(elapsed)||from<0||from>duration||elapsed<0||
       annotations.duration!=duration||bool(binding)!=bool(target))return {};
    SplinePlaybackStep out;
    const double remaining=duration-from;
    if(!looping||elapsed==0||elapsed<remaining){
        out.time=elapsed>=remaining?duration:from+elapsed;
        out.finished=!looping&&out.time==duration;
    }else{
        const double after=elapsed-remaining;
        const double extra=std::floor(after/duration);
        if(!std::isfinite(extra)||extra>=64)return {};
        out.loops=1+static_cast<unsigned>(extra);
        out.time=std::fmod(after,duration);
    }
    auto pose=target?SampleBoundSplinePose(clip,*binding,out.time,target->reference,
        target->referenceFloats,target->name,identityOrderConfirmed):clip.sample(out.time);
    if(!pose)return {};
    out.pose=std::move(*pose);
    auto timeline=annotations.inRangeTimeline();
    auto append=[&](double a,double b,bool wrap){
        auto events=CollectAnimationEvents(timeline,duration,a,b,wrap);
        if(!events||events->size()>100000-out.events.size())return false;
        out.events.insert(out.events.end(),events->begin(),events->end());
        return true;
    };
    if(!out.loops){
        if(!append(from,out.time,false))return {};
    }else{
        if(!append(from,duration,false))return {};
        for(unsigned i=1;i<out.loops;++i)
            if(!append(duration,duration,true))return {};
        if(!append(duration,out.time,true))return {};
    }
    if(motion){
        const auto& track=motion->track;
        if(!std::isfinite(track.duration)||track.duration<=0||
           std::abs(track.duration-duration)>std::max(.001,duration*.02))return {};
        auto a=track.sample((from/duration)*track.duration);
        auto b=track.sample((out.time/duration)*track.duration);
        auto start=track.sample(0),end=track.sample(track.duration);
        if(!a||!b||!start||!end)return {};
        ReferenceFrameSample delta{};
        for(unsigned j=0;j<3;++j){
            delta.translation[j]=b->translation[j]-a->translation[j]+
                out.loops*(end->translation[j]-start->translation[j]);
            if(!std::isfinite(delta.translation[j]))return {};
        }
        delta.yaw=b->yaw-a->yaw+out.loops*(end->yaw-start->yaw);
        if(!std::isfinite(delta.yaw))return {};
        out.rawMotionDelta=delta;
    }
    return out;
}
 // Own the decoded portable clip and source metadata as one independent
 // asset. No native animation objects or native ownership are created.
struct PreparedSplinePlayback {
    SplineClip clip;
    SplinePoseBinding binding;
    ExtractedAnnotations annotations;
    std::optional<ExtractedReferenceFrame> motion;
    std::optional<SplinePlaybackStep> advance(double from,double elapsed,bool looping)const{
        return AdvanceSplinePlayback(clip,annotations,motion?&*motion:nullptr,
            from,elapsed,looping);
    }
};
inline std::optional<PreparedSplinePlayback> PrepareSplinePlayback(
    const std::vector<unsigned char>& original,const PackView& parsed,
    const PackRelocated& pack){
    if(!parsed.fixups||original.size()!=parsed.extent||
       original.size()!=pack.bytes.size())return {};
    auto binding=ReadSplinePoseBinding(pack,parsed);
    auto clip=ReadSplineClip(pack,parsed);
    auto annotations=ReadAnnotations(original,parsed);
    if(!binding||!clip||!annotations||annotations->duration!=clip->duration)return {};
    std::optional<ExtractedReferenceFrame> motion;
    const auto referenceCount=std::count_if(parsed.objects.begin(),parsed.objects.end(),
        [](const auto& o){return o.name=="hkaDefaultAnimatedReferenceFrame";});
    // An unknown extracted-motion class must not be treated as absent.
    const bool hasMotion=pack.edges.contains(pack.animation+0x20);
    if(hasMotion||referenceCount){
        if(!hasMotion||referenceCount!=1)return {};
        motion=ReadReferenceFrame(original,parsed);
        if(!motion)return {};
    }
    return PreparedSplinePlayback{std::move(*clip),std::move(*binding),
        std::move(*annotations),std::move(motion)};
}
}
