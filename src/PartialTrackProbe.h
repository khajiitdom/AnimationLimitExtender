#pragma once
#include "CommonRigPrefix.h"
#include "PlaybackFrame.h"
namespace ale {
// Offline-only hypothesis experiment. No map, session or frame escapes
// this function. Never call from graph publication or normal admission.
enum class PartialTrackStatus { Rejected, FrameRejected, Passed };
struct PartialTrackReport {
    PartialTrackStatus status=PartialTrackStatus::Rejected;
    PrefixCandidateStatus candidate=PrefixCandidateStatus::Invalid;
    std::size_t samples=0,animatedBones=0,untouchedBones=0,animatedFloats=0,untouchedFloats=0;
    std::size_t projectedEvents=0;
    PoseComparison addressedErrors;
};
inline PartialTrackReport ProbePartialTrackHypothesis(const PreparedSplinePlayback& asset,
    const SkeletonData& source,const SkeletonData& target){
    using P=PrefixCandidateStatus;
    PartialTrackReport out;
    const auto evidence=InspectPrefixCandidate(asset,source,target);
    out.candidate=evidence.status;
    if(evidence.status!=P::UnnamedHypothesis&&evidence.status!=P::PartiallyNamedHypothesis&&
       evidence.status!=P::FullyNamedCandidate)return out;
    auto binding=asset.binding;
    // Materialize the hypothetical positional mapping ONLY in this local
    // experiment, without relaxing ResolvePoseMapping or session gates.
    for(std::size_t i=0;i<binding.transforms;++i)
        binding.transformMap.push_back(static_cast<std::uint16_t>(i));
    out.status=PartialTrackStatus::FrameRejected;
    out.addressedErrors.tracks=binding.transforms;
    out.addressedErrors.floatTracks=binding.floats;
    const auto duration=asset.clip.duration;
    double from=0;
    for(double when:{0.,duration*.25,duration*.5,duration*.75,duration}){
        auto step=AdvanceSplinePlayback(asset.clip,asset.annotations,
            asset.motion?&*asset.motion:nullptr,from,when-from,false,&binding,&target,false);
        if(!step||std::abs(step->time-when)>1e-12*std::max(1.,when))return out;
        auto frame=MakePlaybackFrame(*step,binding,target);
        auto raw=asset.clip.sample(when);
        if(!frame||!raw||frame->bones.size()!=binding.transforms||
           frame->floats.size()!=binding.floats||
           raw->transforms.size()!=binding.transforms||raw->floats.size()!=binding.floats)return out;
        // Private destination initialized to a deliberately non-reference
        // pose. Sparse frames must not reset its unaddressed channels.
        DecodedPoseClip::Pose before;
        before.transforms=target.reference;before.floats=target.referenceFloats;
        for(auto& bone:before.transforms)bone.translation={-123.,-456.,-789.};
        for(auto& v:before.floats)v=-321.;
        auto after=before;
        std::vector<bool> writtenBones(after.transforms.size()),writtenFloats(after.floats.size());
        DecodedPoseClip::Pose addressed;
        for(std::size_t i=0;i<frame->bones.size();++i){
            const auto& bone=frame->bones[i];
            if(bone.index!=i||bone.index>=writtenBones.size()||writtenBones[bone.index])return out;
            writtenBones[bone.index]=true;
            auto& dst=after.transforms[bone.index];
            for(unsigned k=0;k<3;++k){dst.translation[k]=bone.translation[k];dst.scale[k]=bone.scale[k];}
            for(unsigned k=0;k<4;++k)dst.rotation[k]=bone.rotation[k];
            addressed.transforms.push_back(dst);
        }
        for(std::size_t i=0;i<frame->floats.size();++i){
            const auto& slot=frame->floats[i];
            if(slot.index!=binding.floatMap[i]||slot.index>=writtenFloats.size()||writtenFloats[slot.index])return out;
            writtenFloats[slot.index]=true;
            after.floats[slot.index]=slot.value;addressed.floats.push_back(slot.value);
        }
        for(std::size_t i=0;i<writtenBones.size();++i)
            if(!writtenBones[i]&&(after.transforms[i].translation!=before.transforms[i].translation||
               after.transforms[i].rotation!=before.transforms[i].rotation||
               after.transforms[i].scale!=before.transforms[i].scale))return out;
        for(std::size_t i=0;i<writtenFloats.size();++i)
            if(!writtenFloats[i]&&after.floats[i]!=before.floats[i])return out;
        if(!AccumulatePoseErrors(out.addressedErrors,out.samples,addressed,raw->transforms,raw->floats))return out;
        ++out.samples;out.addressedErrors.frames=out.samples;
        out.animatedBones=frame->bones.size();out.animatedFloats=frame->floats.size();
        out.untouchedBones=writtenBones.size()-out.animatedBones;
        out.untouchedFloats=writtenFloats.size()-out.animatedFloats;
        out.projectedEvents+=frame->projectedEvents.size();
        from=step->time;
    }
    // Only quantization and isolated sparse transport are compared here.
    // Not independent bone-order evidence, blending, lockTranslation,
    // event dispatch, root-motion composition or native graph playback.
    if(out.addressedErrors.within(.01,.1,.001,.001))
        out.status=PartialTrackStatus::Passed;
    return out;
}
}
