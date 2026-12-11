#pragma once
#include "SplinePoseBinding.h"
#include "SkeletonRead.h"
namespace ale {
// Evidence for one already resident asset and its current graph only.
// Matching serialized/native metadata is not proof of effective native
// bone order, and cannot be transferred to another HKX or graph.
enum class ResidentBindingEvidence {
    UnverifiedIdentity, MetadataMismatch, InvalidTarget,
    InvalidMap, OmittedTransformMap, ExplicitMapCandidate
};
inline ResidentBindingEvidence InspectResidentBinding(
    const SplinePoseBinding& serialized,const SplinePoseBinding& observed,
    const SkeletonData& target,bool sameResidentAssetVerified){
    using E=ResidentBindingEvidence;
    if(!sameResidentAssetVerified)return E::UnverifiedIdentity;
    if(serialized.transforms!=observed.transforms||serialized.floats!=observed.floats||
       serialized.skeletonName!=observed.skeletonName||serialized.blend!=observed.blend||
       serialized.transformMap!=observed.transformMap||serialized.floatMap!=observed.floatMap)
        return E::MetadataMismatch;
    if(!ValidateSkeletonSnapshot(target)||serialized.skeletonName!=target.name)
        return E::InvalidTarget;
    if(!serialized.transforms||serialized.transforms>4096||
       serialized.floats!=serialized.floatMap.size()||serialized.blend!=0)
        return E::InvalidMap;
    std::vector<bool> usedFloats(target.floatNames.size(),false);
    for(auto slot:serialized.floatMap){
        if(slot>=usedFloats.size()||usedFloats[slot])return E::InvalidMap;
        usedFloats[slot]=true;
    }
    // Count equality and successful native sampling do not establish
    // effective mapping of an omitted map. Even unequal counts are
    // retained as observations, not translated into guessed indices.
    if(serialized.transformMap.empty())return E::OmittedTransformMap;
    if(!ResolvePoseMapping(serialized.transforms,target.reference.size(),
        serialized.transformMap,false))return E::InvalidMap;
    return E::ExplicitMapCandidate;
}
inline const char* ResidentBindingEvidenceName(ResidentBindingEvidence e){
    switch(e){
        case ResidentBindingEvidence::UnverifiedIdentity:return "unverified-identity";
        case ResidentBindingEvidence::MetadataMismatch:return "metadata-mismatch";
        case ResidentBindingEvidence::InvalidTarget:return "invalid-target";
        case ResidentBindingEvidence::InvalidMap:return "invalid-map";
        case ResidentBindingEvidence::OmittedTransformMap:return "omitted-transform-map";
        case ResidentBindingEvidence::ExplicitMapCandidate:return "explicit-map-candidate";
    }
    return "unknown";
}
}
