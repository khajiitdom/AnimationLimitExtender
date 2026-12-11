#pragma once
#include "NamedSkeletonPlayback.h"

namespace ale {
// Explicit source-rig provenance must come from outside the animation
// (e.g. its export project). The caller's assertion is NOT inferred from
// hierarchy similarity, filename, count, or an omitted map. Offline only.
inline std::optional<SplinePoseBinding> ResolveSourceSkeletonBinding(
    const PreparedSplinePlayback& asset,const SkeletonData& source,
    const SkeletonData& target,bool sourceOrderExternallyConfirmed){
    const auto& b=asset.binding;
    if(!sourceOrderExternallyConfirmed||b.skeletonName!=source.name||
       b.blend!=0||b.floatMap.size()!=b.floats)return {};
    auto hierarchy=CompareSkeletonHierarchy(source,target);
    auto sourceMap=ResolvePoseMapping(b.transforms,source.reference.size(),b.transformMap,true);
    if(!hierarchy||!sourceMap)return {};
    if(!asset.annotations.tracks.empty()&&asset.annotations.tracks.size()!=b.transforms)return {};
    SplinePoseBinding out=b;
    out.transformMap.clear();
    for(std::size_t i=0;i<sourceMap->size();++i){
        const auto bone=(*sourceMap)[i];
        if(!asset.annotations.tracks.empty()){
            const auto& name=asset.annotations.tracks[i].name;
            if(!name.empty()&&name!=source.boneNames[bone])return {};
        }
        out.transformMap.push_back((*hierarchy)[bone]);
    }
    std::map<std::string,std::uint16_t> targetFloats;
    for(std::size_t i=0;i<target.floatNames.size();++i)
        if(!targetFloats.emplace(target.floatNames[i],static_cast<std::uint16_t>(i)).second)return {};
    std::map<std::string,std::size_t> sourceFloats;
    for(std::size_t i=0;i<source.floatNames.size();++i)
        if(!sourceFloats.emplace(source.floatNames[i],i).second)return {};
    out.floatMap.clear();
    std::vector<bool> used(source.floatNames.size(),false);
    for(auto slot:b.floatMap){
        if(slot>=used.size()||used[slot])return {};
        used[slot]=true;
        auto it=targetFloats.find(source.floatNames[slot]);
        if(it==targetFloats.end())return {};
        out.floatMap.push_back(it->second);
    }
    return out;
}
}
