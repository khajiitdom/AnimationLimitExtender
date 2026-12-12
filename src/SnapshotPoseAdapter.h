#pragma once
#include "GraphPoseEvidence.h"
#include "PrivatePoseAdapter.h"
namespace ale {
// Diagnostic integration only. A copied evaluated graph pose is the
// initial destination, NOT an independently timed output of this clip.
// No native pointer, binding, mapped frame or destination escapes.
enum class SnapshotAdapterStatus {
    SnapshotUnavailable, MappingRejected, InvalidBaseline, FrameRejected, Passed
};
inline const char* SnapshotAdapterName(SnapshotAdapterStatus s){
    switch(s){
        case SnapshotAdapterStatus::SnapshotUnavailable:return "snapshot-unavailable";
        case SnapshotAdapterStatus::MappingRejected:return "mapping-rejected";
        case SnapshotAdapterStatus::InvalidBaseline:return "invalid-baseline";
        case SnapshotAdapterStatus::FrameRejected:return "frame-rejected";
        case SnapshotAdapterStatus::Passed:return "passed";
    }
    return "unknown";
}
struct SnapshotAdapterReport {
    SnapshotAdapterStatus status=SnapshotAdapterStatus::SnapshotUnavailable;
    MappingShapeReport mapping;
    bool hypothesis=false;
    std::size_t samples=0,addressedBones=0,untouchedBones=0,
        addressedFloats=0,untouchedFloats=0,lockedTranslations=0;
    PoseComparison addressedErrors,baselineReferenceErrors;
};
inline SnapshotAdapterReport ProbeSnapshotAdapter(const SplineClip& clip,
    const SplinePoseBinding& source,const SkeletonData& target,
    const GraphPoseReport& graph,bool allowOmittedHypothesis){
    using S=SnapshotAdapterStatus;using M=MappingShape;
    SnapshotAdapterReport out;
    out.mapping=DescribeMappingShape(source,target);
    if(graph.status!=GraphPoseStatus::Observed||
       graph.bones.size()!=target.reference.size())return out;
    out.status=S::MappingRejected;
    auto binding=source;
    if(out.mapping.shape==M::OmittedPartial||out.mapping.shape==M::OmittedEqual){
        if(!allowOmittedHypothesis)return out;
        out.hypothesis=true;
        for(std::size_t i=0;i<binding.transforms;++i)
            binding.transformMap.push_back(static_cast<std::uint16_t>(i));
    }else if(out.mapping.shape!=M::ExplicitIdentityPrefix&&out.mapping.shape!=M::ExplicitNonPrefix)return out;
    out.status=S::InvalidBaseline;
    PrivatePoseBuffer before;
    auto narrow=[](double x,float& dst){
        if(!std::isfinite(x)||std::abs(x)>(std::numeric_limits<float>::max)())return false;
        dst=static_cast<float>(x);return std::isfinite(dst);
    };
    for(const auto& p:graph.bones){
        PrivatePoseBuffer::Bone bone;
        for(unsigned k=0;k<3;++k)
            if(!narrow(p.translation[k],bone.translation[k])||!narrow(p.scale[k],bone.scale[k]))return out;
        for(unsigned k=0;k<4;++k)if(!narrow(p.rotation[k],bone.rotation[k]))return out;
        if(!ValidPrivateBone(bone))return out;
        before.bones.push_back(bone);
    }
    // Native graph float output is unavailable. These channels use
    // reference defaults for a separate private transport experiment.
    for(auto value:target.referenceFloats){
        float v=0;if(!narrow(value,v))return out;before.floats.push_back(v);
    }
    out.baselineReferenceErrors=graph.referenceErrors;
    out.status=S::FrameRejected;
    out.addressedErrors.tracks=binding.transforms;
    out.addressedErrors.floatTracks=binding.floats;
    const auto duration=clip.duration;
    for(double when:{0.,duration*.25,duration*.5,duration*.75,duration}){
        auto raw=clip.sample(when);
        auto full=SampleBoundSplinePose(clip,binding,when,target.reference,
            target.referenceFloats,target.name,false);
        if(!raw||!full||raw->transforms.size()!=binding.transforms||
           raw->floats.size()!=binding.floats)return out;
        SplinePlaybackStep step;step.time=when;step.pose=std::move(*full);
        auto frame=MakePlaybackFrame(step,binding,target);
        if(!frame)return out;
        PrivatePoseBuffer staged;
        const auto applied=StagePrivatePose(*frame,binding,target,before,staged);
        if(applied.status!=PrivatePoseStatus::Applied||
           applied.bonesWritten!=binding.transforms||applied.floatsWritten!=binding.floats)return out;
        std::vector<bool> bones(before.bones.size()),floats(before.floats.size());
        DecodedPoseClip::Pose addressed;
        auto expected=*raw;
        for(std::size_t i=0;i<binding.transformMap.size();++i){
            const auto index=binding.transformMap[i];bones[index]=true;
            const auto& p=staged.bones[index];
            DecodedTransform v;
            for(unsigned k=0;k<3;++k){v.translation[k]=p.translation[k];v.scale[k]=p.scale[k];}
            for(unsigned k=0;k<4;++k)v.rotation[k]=p.rotation[k];
            if(target.lockTranslation[index]){
                if(p.translation!=before.bones[index].translation)return out;
                for(unsigned k=0;k<3;++k)expected.transforms[i].translation[k]=before.bones[index].translation[k];
            }
            addressed.transforms.push_back(v);
        }
        for(auto index:binding.floatMap){floats[index]=true;addressed.floats.push_back(staged.floats[index]);}
        for(std::size_t i=0;i<bones.size();++i)
            if(!bones[i]&&staged.bones[i]!=before.bones[i])return out;
        for(std::size_t i=0;i<floats.size();++i)
            if(!floats[i]&&staged.floats[i]!=before.floats[i])return out;
        if(!AccumulatePoseErrors(out.addressedErrors,out.samples,addressed,
            expected.transforms,expected.floats))return out;
        ++out.samples;out.addressedErrors.frames=out.samples;
        out.addressedBones=applied.bonesWritten;out.addressedFloats=applied.floatsWritten;
        out.untouchedBones=bones.size()-out.addressedBones;
        out.untouchedFloats=floats.size()-out.addressedFloats;
        out.lockedTranslations=applied.lockedTranslationsPreserved;
    }
    if(out.addressedErrors.within(.01,.1,.001,.001))out.status=S::Passed;
    return out;
}
}
