#pragma once
#include "SplinePlayback.h"
namespace ale {
// Name evidence from serialized animation annotations and a target skeleton.
// Never assume identity merely because the number of tracks matches.
// This is a portable pose binding, not a native engine binding.
enum class SkeletonEvidence { NameMismatch, ShapeMismatch, MissingNames, OrderMismatch, Matched };
inline SkeletonEvidence CheckSkeletonEvidence(const PreparedSplinePlayback& asset,
    const SkeletonData& skeleton){
    const auto& b=asset.binding;
    if(b.skeletonName.empty()||b.skeletonName!=skeleton.name)return SkeletonEvidence::NameMismatch;
    if(skeleton.reference.size()!=skeleton.boneNames.size()||
       skeleton.referenceFloats.size()!=skeleton.floatNames.size()||
       b.floatMap.size()!=b.floats||b.blend!=0)return SkeletonEvidence::ShapeMismatch;
    auto map=ResolvePoseMapping(b.transforms,skeleton.reference.size(),b.transformMap,true);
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
    return AdvanceSplinePlayback(asset.clip,asset.annotations,
        asset.motion?&*asset.motion:nullptr,from,elapsed,looping,
        &asset.binding,&skeleton,true);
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
