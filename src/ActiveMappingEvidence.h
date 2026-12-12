#pragma once
#include "MappingSemantics.h"
namespace ale {
// Call-scoped observation of actual native activation metadata. The
// booleans are identity checks supplied by the observer, not ownership.
enum class ActiveMappingStatus {
    Unverified, UnsupportedShape, DivergentBinding, MapperPresent, OmittedMap, ExplicitMap
};
struct ActiveMappingObservation {
    SplinePoseBinding slot,control;
    std::size_t transformWeights=0,floatWeights=0;
    bool stableIdentity=false,clipUsesControlBinding=false,
        sameSlotBinding=false,sameAnimation=false,mapperPresent=false;
};
inline ActiveMappingStatus InspectActiveMapping(const ActiveMappingObservation& a){
    using S=ActiveMappingStatus;
    if(!a.stableIdentity)return S::Unverified;
    if(InspectMappingMetadata(a.slot)!=MappingMetadataIssue::None||
       InspectMappingMetadata(a.control)!=MappingMetadataIssue::None||
       a.transformWeights!=a.control.transforms||a.floatWeights!=a.control.floats)
        return S::UnsupportedShape;
    if(!a.clipUsesControlBinding||!a.sameSlotBinding||!a.sameAnimation||
       a.slot.skeletonName!=a.control.skeletonName||
       a.slot.transforms!=a.control.transforms||a.slot.floats!=a.control.floats||
       a.slot.transformMap!=a.control.transformMap||a.slot.floatMap!=a.control.floatMap)
        return S::DivergentBinding;
    if(a.mapperPresent)return S::MapperPresent;
    return a.control.transformMap.empty()?S::OmittedMap:S::ExplicitMap;
}
// Diagnostic reason details remain separate from the coarse status.
struct ActiveMappingDetails {
    ActiveMappingStatus status=ActiveMappingStatus::Unverified;
    MappingMetadataIssue slotIssue=MappingMetadataIssue::None;
    MappingMetadataIssue controlIssue=MappingMetadataIssue::None;
    bool transformWeightMismatch=false,floatWeightMismatch=false;
};
inline ActiveMappingDetails DescribeActiveMapping(const ActiveMappingObservation& a){
    ActiveMappingDetails out;out.status=InspectActiveMapping(a);
    if(!a.stableIdentity)return out;
    out.slotIssue=InspectMappingMetadata(a.slot);
    out.controlIssue=InspectMappingMetadata(a.control);
    out.transformWeightMismatch=a.transformWeights!=a.control.transforms;
    out.floatWeightMismatch=a.floatWeights!=a.control.floats;
    return out;
}
inline const char* ActiveMappingName(ActiveMappingStatus status){
    switch(status){
        case ActiveMappingStatus::Unverified:return "unverified";
        case ActiveMappingStatus::UnsupportedShape:return "unsupported-shape";
        case ActiveMappingStatus::DivergentBinding:return "divergent-binding";
        case ActiveMappingStatus::MapperPresent:return "opaque-mapper-present";
        case ActiveMappingStatus::OmittedMap:return "omitted-map-at-activation";
        case ActiveMappingStatus::ExplicitMap:return "explicit-map-at-activation";
    }
    return "unknown";
}
}
