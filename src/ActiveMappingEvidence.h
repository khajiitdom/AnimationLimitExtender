#pragma once
#include "SplinePoseBinding.h"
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
    const auto valid=[](const SplinePoseBinding& b){
        if(b.skeletonName.empty()||!b.transforms||b.transforms>4096||
           b.floats>4096||b.blend!=0||
           (!b.transformMap.empty()&&b.transformMap.size()!=b.transforms)||
           b.floatMap.size()!=b.floats)return false;
        auto indices=[](const auto& map){
            std::vector<bool> used(4096);
            for(auto v:map){if(v>=used.size()||used[v])return false;used[v]=true;}
            return true;
        };
        return indices(b.transformMap)&&indices(b.floatMap);
    };
    if(!valid(a.slot)||!valid(a.control)||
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
