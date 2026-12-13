#pragma once
#include "IsolatedClipCapture.h"
namespace ale {
// Research-only contract for owned copies of independent bone-conversion
// results. Coverage is normalized per bone (0 or 1) by an external
// producer; NOT an interpretation of Havok's undocumented scratch mask.
// Uncovered values may be unwritten and are never treated as reference pose.
// No native function invocation, native ownership or publication.
struct ConvertedPoseSample {
    ClipCaptureKey before{},after{};
    double timeBefore=0,timeAfter=0;
    std::vector<std::uint8_t> coverageFirst,coverageSecond;
    std::vector<GraphPoseLanes> first,second;
};
enum class ConversionEvidenceStatus { Invalid, Unsupported, Ambiguous, Mismatch, Compared };
struct ConversionEvidenceReport {
    ConversionEvidenceStatus status=ConversionEvidenceStatus::Invalid;
    std::size_t coveredBones=0,comparedSamples=0;
    std::vector<std::uint16_t> candidate;
    PoseComparison errors;
};
inline ConversionEvidenceReport CompareConvertedPose(
    const PreparedSplinePlayback& asset,const SkeletonData& target,
    ClipCaptureKey key,std::span<const ConvertedPoseSample> samples,
    bool independentlyEvaluated,bool coverageSemanticsConfirmed,
    bool originalBindingUsed,bool stableOwnership){
    using S=ConversionEvidenceStatus;
    ConversionEvidenceReport out;
    if(!independentlyEvaluated||!coverageSemanticsConfirmed||!originalBindingUsed||
       !stableOwnership||!key.asset||!key.rig||!key.graphGeneration||!key.clipInstance||
       !ValidateSkeletonSnapshot(target)||!UniqueRigNames(target)||
       target.reference.size()>512||samples.size()!=7)return out;
    const auto shape=DescribeMappingShape(asset.binding,target).shape;
    const auto& binding=asset.binding;
    const bool omitted=shape==MappingShape::OmittedPartial||shape==MappingShape::OmittedEqual;
    if(!omitted&&shape!=MappingShape::ExplicitIdentityPrefix&&shape!=MappingShape::ExplicitNonPrefix){
        out.status=S::Unsupported;return out;
    }
    const auto schedule=ClipSampleSchedule(asset.clip.duration,true);
    if(!schedule)return out;
    const auto n=target.reference.size();
    std::vector<std::uint16_t> covered;
    TimedPoseReference fit,holdout;
    fit.duration=holdout.duration=asset.clip.duration;
    for(std::size_t i=0;i<samples.size();++i){
        const auto& s=samples[i];
        if(s.before!=key||s.after!=key||s.timeBefore!=(*schedule)[i]||
           s.timeAfter!=s.timeBefore||s.coverageFirst.size()!=n||
           s.coverageSecond!=s.coverageFirst||s.first.size()!=n||s.second.size()!=n||
           (i&&s.coverageFirst!=samples.front().coverageFirst))return out;
        if(!i){
            for(std::size_t j=0;j<n;++j){
                if(s.coverageFirst[j]>1)return out;
                if(s.coverageFirst[j])covered.push_back(static_cast<std::uint16_t>(j));
            }
            out.coveredBones=covered.size();
            // First experiment is restricted to one-to-one coverage.
            if(covered.size()!=binding.transforms){out.status=S::Unsupported;return out;}
            fit.tracks=holdout.tracks=covered.size();
        }
        auto& reference=i%2?holdout:fit;
        reference.times.push_back(s.timeBefore);
        for(auto j:covered){
            const auto& a=s.first[j];const auto& b=s.second[j];
            for(unsigned lane:{0u,1u,2u,4u,5u,6u,7u,8u,9u,10u})
                if(!std::isfinite(a[lane])||a[lane]!=b[lane])return out;
            DecodedTransform pose;
            double norm=0;
            for(unsigned k=0;k<3;++k){pose.translation[k]=a[k];pose.scale[k]=a[k+8];}
            for(unsigned k=0;k<4;++k){pose.rotation[k]=a[k+4];norm+=pose.rotation[k]*pose.rotation[k];}
            if(std::abs(norm-1.)>.01)return out;
            reference.transforms.push_back(pose);
        }
    }
    std::vector<std::uint16_t> mapping=binding.transformMap;
    if(omitted){
        auto evidence=InspectImplicitMapping(asset.clip,fit,.01,.1,.001,true);
        if(!evidence||evidence->tracks.size()!=binding.transforms)return out;
        auto assignment=ResolveMappingAssignment(*evidence);
        if(assignment.status!=MappingAssignmentStatus::Unique){out.status=S::Ambiguous;return out;}
        mapping.clear();
        for(auto i:assignment.candidate)mapping.push_back(covered[i]);
    }
    if(!asset.annotations.tracks.empty()&&asset.annotations.tracks.size()!=mapping.size())return out;
    std::vector<std::size_t> compact;
    for(std::size_t i=0;i<mapping.size();++i){
        auto it=std::lower_bound(covered.begin(),covered.end(),mapping[i]);
        if(it==covered.end()||*it!=mapping[i])return out;
        if(!asset.annotations.tracks.empty()){
            const auto& name=asset.annotations.tracks[i].name;
            if(!name.empty()&&name!=target.boneNames[mapping[i]])return out;
        }
        compact.push_back(static_cast<std::size_t>(it-covered.begin()));
    }
    out.errors.tracks=mapping.size();
    // Fit and holdout are disjoint. Explicit mappings also compare fit
    // samples; omitted mappings are evaluated independently on holdout.
    auto compare=[&](const TimedPoseReference& ref){
        for(std::size_t i=0;i<ref.times.size();++i){
            auto raw=asset.clip.sample(ref.times[i]);
            if(!raw||raw->transforms.size()!=mapping.size())return false;
            raw->floats.clear();
            std::vector<DecodedTransform> expected;
            for(auto j:compact)expected.push_back(ref.transforms[i*ref.tracks+j]);
            if(!AccumulatePoseErrors(out.errors,out.comparedSamples,*raw,expected,{}))return false;
            ++out.comparedSamples;
        }
        return true;
    };
    if((!omitted&&!compare(fit))||!compare(holdout))return out;
    out.errors.frames=out.comparedSamples;
    if(!out.errors.within(.01,.1,.001,0)){out.status=S::Mismatch;return out;}
    out.candidate=std::move(mapping);out.status=S::Compared;return out;
}
// Immutable private preview: the validated candidate belongs to this
// exact copied clip and rig, not to a caller-provided report or mutable map.
// Research values only, never a native producer or publication permit.
class ComparedConversionPreview {
    ClipCaptureKey key_;
    PreparedSplinePlayback asset_;
    SkeletonData target_;
    ComparedConversionPreview(ClipCaptureKey key,PreparedSplinePlayback asset,SkeletonData target):
        key_(key),asset_(std::move(asset)),target_(std::move(target)){}
public:
    static std::optional<ComparedConversionPreview> create(
        const PreparedSplinePlayback& asset,const SkeletonData& target,ClipCaptureKey key,
        std::span<const ConvertedPoseSample> samples,bool independentlyEvaluated,
        bool coverageSemanticsConfirmed,bool originalBindingUsed,bool stableOwnership){
        // Validate owned values, so later changes to caller metadata
        // cannot alter the preview. Caller serializes access during copy.
        PreparedSplinePlayback owned=asset;
        SkeletonData rig=target;
        auto evidence=CompareConvertedPose(owned,rig,key,samples,independentlyEvaluated,
            coverageSemanticsConfirmed,originalBindingUsed,stableOwnership);
        if(evidence.status!=ConversionEvidenceStatus::Compared)return {};
        owned.binding.transformMap=std::move(evidence.candidate);
        return ComparedConversionPreview(key,std::move(owned),std::move(rig));
    }
    std::optional<PlaybackFrame> sample(ClipCaptureKey current,double time)const{
        if(current!=key_||!std::isfinite(time)||time<0||time>asset_.clip.duration)return {};
        auto pose=SampleBoundSplinePose(asset_.clip,asset_.binding,time,target_.reference,
            target_.referenceFloats,target_.name,false);
        if(!pose)return {};
        SplinePlaybackStep step;step.time=time;step.pose=std::move(*pose);
        auto frame=MakePlaybackFrame(step,asset_.binding,target_);
        if(!frame)return {};
        // Evidence covers bones only; do not release events, raw motion
        // or floats as if they were independently compared.
        frame->floats.clear();
        return frame;
    }
};
}
