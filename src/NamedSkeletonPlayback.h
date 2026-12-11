#pragma once
#include "SplinePlayback.h"
namespace ale {
// Name evidence from serialized animation annotations and a target skeleton.
// Never assume identity merely because the number of tracks matches.
// This is a portable pose binding, not a native engine binding.
enum class SkeletonEvidence { NameMismatch, ShapeMismatch, MissingNames, OrderMismatch, Matched };
// Only fully named tracks can provide an independent non-prefix mapping.
// Never infer an unnamed subset from a count or matching skeleton label.
inline std::optional<std::vector<std::uint16_t>> ResolveNamedSubsetMap(
    const PreparedSplinePlayback& asset,const SkeletonData& skeleton){
    const auto& b=asset.binding;
    if(!b.transformMap.empty()||!b.transforms||
       b.transforms>=skeleton.reference.size()||
       !ValidateSkeletonSnapshot(skeleton)||b.skeletonName!=skeleton.name||
       asset.annotations.tracks.size()!=b.transforms)return {};
    std::map<std::string,std::uint16_t> indices;
    for(std::size_t i=0;i<skeleton.boneNames.size();++i)
        if(!indices.emplace(skeleton.boneNames[i],static_cast<std::uint16_t>(i)).second)return {};
    std::vector<bool> used(skeleton.boneNames.size(),false);
    std::vector<std::uint16_t> map;
    for(const auto& track:asset.annotations.tracks){
        auto it=indices.find(track.name);
        if(it==indices.end()||used[it->second])return {};
        used[it->second]=true;map.push_back(it->second);
    }
    return map;
}
inline SkeletonEvidence CheckSkeletonEvidence(const PreparedSplinePlayback& asset,
    const SkeletonData& skeleton){
    const auto& b=asset.binding;
    if(b.skeletonName.empty()||b.skeletonName!=skeleton.name)return SkeletonEvidence::NameMismatch;
    if(skeleton.reference.size()!=skeleton.boneNames.size()||
       skeleton.referenceFloats.size()!=skeleton.floatNames.size()||
       b.floatMap.size()!=b.floats||b.blend!=0)return SkeletonEvidence::ShapeMismatch;
    auto map=ResolvePoseMapping(b.transforms,skeleton.reference.size(),b.transformMap,true);
    if(!map&&b.transformMap.empty()&&b.transforms<skeleton.reference.size()){
        if(auto named=ResolveNamedSubsetMap(asset,skeleton))
            map=ResolvePoseMapping(b.transforms,skeleton.reference.size(),*named,false);
    }
    if(!map)return SkeletonEvidence::ShapeMismatch;
    for(auto slot:b.floatMap)
        if(slot>=skeleton.referenceFloats.size())return SkeletonEvidence::ShapeMismatch;
    if(asset.annotations.tracks.size()!=b.transforms)return SkeletonEvidence::MissingNames;
    for(std::size_t i=0;i<b.transforms;++i){
        const auto& name=asset.annotations.tracks[i].name;
        if(name.empty())return SkeletonEvidence::MissingNames;
        const auto& expected=skeleton.boneNames[(*map)[i]];
        if(name!=expected||
           std::count(skeleton.boneNames.begin(),skeleton.boneNames.end(),name)!=1)
            return SkeletonEvidence::OrderMismatch;
    }
    return SkeletonEvidence::Matched;
}
inline std::optional<SplinePlaybackStep> AdvanceNamedSkeletonPlayback(
    const PreparedSplinePlayback& asset,const SkeletonData& skeleton,
    double from,double elapsed,bool looping){
    if(CheckSkeletonEvidence(asset,skeleton)!=SkeletonEvidence::Matched)return {};
    // Materialize the independently named mapping only into a private
    // binding copy. The source asset and native graph remain unchanged.
    auto binding=asset.binding;
    if(binding.transformMap.empty()&&binding.transforms<skeleton.reference.size()){
        auto named=ResolveNamedSubsetMap(asset,skeleton);
        if(!named)return {};
        binding.transformMap=std::move(*named);
    }
    return AdvanceSplinePlayback(asset.clip,asset.annotations,
        asset.motion?&*asset.motion:nullptr,from,elapsed,looping,
        &binding,&skeleton,true);
}
inline const char* SkeletonEvidenceName(SkeletonEvidence e){
    switch(e){
        case SkeletonEvidence::NameMismatch:return "name-mismatch";
        case SkeletonEvidence::ShapeMismatch:return "shape-mismatch";
        case SkeletonEvidence::MissingNames:return "missing-track-names";
        case SkeletonEvidence::OrderMismatch:return "order-mismatch";
        case SkeletonEvidence::Matched:return "track-names-match";
    }
    return "unknown";
}
}
