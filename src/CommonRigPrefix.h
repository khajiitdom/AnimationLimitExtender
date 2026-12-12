#pragma once
#include "RigIdentityEvidence.h"
#include "SplinePlayback.h"
namespace ale {
// Shared positional prefix of two independently identified rig snapshots.
// Counts are not export-rig provenance. A structural match may still
// have different reference transforms or translation-lock flags.
struct CommonRigPrefix {
    bool valid=false;
    std::size_t bones=0,floatSlots=0;
    std::size_t lockMismatches=0;
    PoseComparison referenceErrors;
    bool referenceCompared=false;
};
inline CommonRigPrefix InspectCommonRigPrefix(const SkeletonData& a,const SkeletonData& b){
    CommonRigPrefix out;
    if(!ValidateSkeletonSnapshot(a)||!ValidateSkeletonSnapshot(b)||
       !UniqueRigNames(a)||!UniqueRigNames(b)||a.name!=b.name)return out;
    out.valid=true;
    const auto n=std::min(a.boneNames.size(),b.boneNames.size());
    const auto f=std::min(a.floatNames.size(),b.floatNames.size());
    while(out.bones<n&&a.boneNames[out.bones]==b.boneNames[out.bones]&&
          a.parents[out.bones]==b.parents[out.bones]){
        if(a.lockTranslation[out.bones]!=b.lockTranslation[out.bones])++out.lockMismatches;
        ++out.bones;
    }
    while(out.floatSlots<f&&a.floatNames[out.floatSlots]==b.floatNames[out.floatSlots])++out.floatSlots;
    DecodedPoseClip::Pose pose;
    pose.transforms.assign(a.reference.begin(),a.reference.begin()+out.bones);
    pose.floats.assign(a.referenceFloats.begin(),a.referenceFloats.begin()+out.floatSlots);
    out.referenceCompared=AccumulatePoseErrors(out.referenceErrors,0,pose,
        std::span<const DecodedTransform>(b.reference).first(out.bones),
        std::span<const double>(b.referenceFloats).first(out.floatSlots));
    if(out.referenceCompared){
        out.referenceErrors.frames=1;out.referenceErrors.tracks=out.bones;
        out.referenceErrors.floatTracks=out.floatSlots;
    }
    return out;
}
enum class PrefixCandidateStatus {
    Invalid, ExplicitMapPresent, OutsideCommonPrefix, ConflictingNames,
    UnnamedHypothesis, PartiallyNamedHypothesis, FullyNamedCandidate
};
struct PrefixCandidateReport {
    PrefixCandidateStatus status=PrefixCandidateStatus::Invalid;
    std::size_t namedTracks=0,commonBones=0,commonFloatSlots=0;
    PoseComparison referenceErrors;
    std::size_t lockMismatches=0;
};
// The report contains NO consumable binding or map. It answers whether
// the clip shape/names contradict a common-index hypothesis, not whether
// the hypothesis is true. Never used by normal playback admission.
inline PrefixCandidateReport InspectPrefixCandidate(const PreparedSplinePlayback& asset,
    const SkeletonData& a,const SkeletonData& b){
    PrefixCandidateReport out;
    const auto& binding=asset.binding;
    const auto prefix=InspectCommonRigPrefix(a,b);
    if(!prefix.valid||binding.skeletonName!=a.name||binding.blend!=0||
       !binding.transforms||binding.floats!=binding.floatMap.size()||
       (!asset.annotations.tracks.empty()&&asset.annotations.tracks.size()!=binding.transforms))return out;
    out.commonBones=prefix.bones;out.commonFloatSlots=prefix.floatSlots;
    if(!binding.transformMap.empty()){
        out.status=PrefixCandidateStatus::ExplicitMapPresent;return out;
    }
    if(binding.transforms>prefix.bones){
        out.status=PrefixCandidateStatus::OutsideCommonPrefix;return out;
    }
    std::vector<bool> used(prefix.floatSlots);
    for(auto slot:binding.floatMap){
        if(slot>=used.size()){out.status=PrefixCandidateStatus::OutsideCommonPrefix;return out;}
        if(used[slot])return out;
        used[slot]=true;
    }
    // Compare only the candidate's addressed values, not the unrelated
    // trailing common bones/slots. Preserve reference differences as data.
    DecodedPoseClip::Pose pose;
    pose.transforms.assign(a.reference.begin(),a.reference.begin()+binding.transforms);
    std::vector<double> floats;
    for(auto slot:binding.floatMap){
        pose.floats.push_back(a.referenceFloats[slot]);floats.push_back(b.referenceFloats[slot]);
    }
    if(!AccumulatePoseErrors(out.referenceErrors,0,pose,
        std::span<const DecodedTransform>(b.reference).first(binding.transforms),floats))return out;
    out.referenceErrors.frames=1;out.referenceErrors.tracks=binding.transforms;
    out.referenceErrors.floatTracks=binding.floats;
    for(std::size_t i=0;i<binding.transforms;++i){
        if(a.lockTranslation[i]!=b.lockTranslation[i])++out.lockMismatches;
        if(asset.annotations.tracks.empty())continue;
        const auto& name=asset.annotations.tracks[i].name;
        if(name.empty())continue;
        ++out.namedTracks;
        if(name!=a.boneNames[i]){
            out.status=PrefixCandidateStatus::ConflictingNames;return out;
        }
    }
    out.status=out.namedTracks==0?PrefixCandidateStatus::UnnamedHypothesis:
        out.namedTracks==binding.transforms?PrefixCandidateStatus::FullyNamedCandidate:
        PrefixCandidateStatus::PartiallyNamedHypothesis;
    return out;
}
}
