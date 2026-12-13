#pragma once
#include "MappingAssignment.h"
#include "PlaybackFrame.h"
namespace ale {
// Offline experiment only. Recompute the candidate from the same clip
// and fit reference, then validate sparse float-width output against
// independent held-out bone samples. No session/graph authorization.
enum class MappedPlaybackStatus {
    InvalidInput, NoUniqueMapping, ConflictingNames, InvalidFrame,
    HoldoutMismatch, Passed
};
struct MappedPlaybackReport {
    MappedPlaybackStatus status=MappedPlaybackStatus::InvalidInput;
    std::size_t samples=0,bones=0,floatSlots=0;
    PoseComparison errors;
    // Research candidate only, populated after successful holdout comparison.
    std::vector<std::uint16_t> candidate;
};
inline MappedPlaybackReport VerifyMappedPlayback(
    const PreparedSplinePlayback& asset,const SkeletonData& target,
    const TimedPoseReference& fit,const TimedPoseReference& holdout,
    double translationTolerance,double rotationTolerance,double scaleTolerance,
    bool independentReferenceAsserted,ReferenceCoverage coverage=ReferenceCoverage::FullClip){
    MappedPlaybackReport out;
    const auto& b=asset.binding;
    const auto n=holdout.times.size(),bones=target.reference.size();
    if(!independentReferenceAsserted||!ValidateSkeletonSnapshot(target)||
       b.skeletonName!=target.name||b.blend!=0||!b.transformMap.empty()||
       b.floats!=b.floatMap.size()||fit.tracks!=bones||
       holdout.tracks!=bones||holdout.floatTracks||!holdout.floats.empty()||
       n<3||n>32||bones>512||
       !ValidTimedReferenceShape(holdout.duration,n,bones,0)||
       holdout.duration!=asset.clip.duration||
       holdout.transforms.size()!=n*bones||
       (coverage==ReferenceCoverage::FullClip&&
        (holdout.times.front()!=0||holdout.times.back()!=holdout.duration)))return out;
    for(std::size_t i=0;i<bones;++i)
        if(std::count(target.boneNames.begin(),target.boneNames.end(),target.boneNames[i])!=1)return out;
    // All holdout interior samples must be absent from the fit set.
    for(std::size_t i=0;i<n;++i){
        const auto t=holdout.times[i];
        if(!std::isfinite(t)||t<0||t>holdout.duration||(i&&t<=holdout.times[i-1]))return out;
        if((coverage==ReferenceCoverage::ObservedWindow||(i&&i+1<n))&&
           std::find(fit.times.begin(),fit.times.end(),t)!=fit.times.end())return out;
    }
    for(const auto& p:holdout.transforms){
        for(double v:p.translation)if(!std::isfinite(v))return out;
        for(double v:p.scale)if(!std::isfinite(v))return out;
        if(!NormalizeQuaternion(p.rotation))return out;
    }
    const auto evidence=InspectImplicitMapping(asset.clip,fit,
        translationTolerance,rotationTolerance,scaleTolerance,true,coverage);
    if(!evidence||evidence->tracks.size()!=b.transforms)return out;
    const auto assignment=ResolveMappingAssignment(*evidence);
    if(assignment.status!=MappingAssignmentStatus::Unique){
        out.status=MappedPlaybackStatus::NoUniqueMapping;return out;
    }
    if(!asset.annotations.tracks.empty()&&asset.annotations.tracks.size()!=b.transforms)return out;
    for(std::size_t i=0;i<b.transforms&&!asset.annotations.tracks.empty();++i){
        const auto& name=asset.annotations.tracks[i].name;
        if(!name.empty()&&name!=target.boneNames[assignment.candidate[i]]){
            out.status=MappedPlaybackStatus::ConflictingNames;return out;
        }
    }
    auto binding=b;binding.transformMap=assignment.candidate;
    out.status=MappedPlaybackStatus::InvalidFrame;
    out.errors.tracks=b.transforms;
    double from=0;
    for(std::size_t i=0;i<n;++i){
        const auto when=holdout.times[i];
        auto step=AdvanceSplinePlayback(asset.clip,asset.annotations,
            asset.motion?&*asset.motion:nullptr,from,when-from,false,&binding,&target,false);
        if(!step||std::abs(step->time-when)>1e-12*std::max(1.,when))return out;
        auto frame=MakePlaybackFrame(*step,binding,target);
        if(!frame||frame->bones.size()!=b.transforms||frame->floats.size()!=b.floats)return out;
        // Compare only mapped transforms, after the actual float-width
        // frame conversion. Float slots, events and root motion are not
        // independently validated by a bone-only reference.
        DecodedPoseClip::Pose actual;
        std::vector<DecodedTransform> expected;
        for(std::size_t j=0;j<frame->bones.size();++j){
            const auto& bone=frame->bones[j];
            if(bone.index!=assignment.candidate[j])return out;
            DecodedTransform p;
            for(unsigned k=0;k<3;++k){p.translation[k]=bone.translation[k];p.scale[k]=bone.scale[k];}
            for(unsigned k=0;k<4;++k)p.rotation[k]=bone.rotation[k];
            actual.transforms.push_back(p);
            expected.push_back(holdout.transforms[i*bones+bone.index]);
        }
        if(!AccumulatePoseErrors(out.errors,i,actual,expected,{}))return out;
        ++out.samples;out.errors.frames=out.samples;
        out.bones=frame->bones.size();out.floatSlots=frame->floats.size();
        from=step->time;
    }
    out.status=out.errors.within(translationTolerance,rotationTolerance,scaleTolerance,0)?
        MappedPlaybackStatus::Passed:MappedPlaybackStatus::HoldoutMismatch;
    if(out.status==MappedPlaybackStatus::Passed)out.candidate=assignment.candidate;
    return out;
}
}
