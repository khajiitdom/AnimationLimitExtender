#pragma once
#include "SplinePoseBinding.h"
#include "SkeletonRead.h"
namespace ale {
// Describe serialized or observed mapping metadata without inferring
// omitted indices, sentinel behavior, additive blending or native output.
enum class MappingMetadataIssue {
    None, MissingSkeletonName, TrackCount, BlendUnsupported,
    TransformMapCount, FloatMapCount, TransformIndex, FloatIndex,
    DuplicateTransform, DuplicateFloat
};
inline const char* MappingMetadataIssueName(MappingMetadataIssue i){
    switch(i){
        case MappingMetadataIssue::None:return "none";
        case MappingMetadataIssue::MissingSkeletonName:return "missing-skeleton-name";
        case MappingMetadataIssue::TrackCount:return "track-count";
        case MappingMetadataIssue::BlendUnsupported:return "blend-unsupported";
        case MappingMetadataIssue::TransformMapCount:return "transform-map-count";
        case MappingMetadataIssue::FloatMapCount:return "float-map-count";
        case MappingMetadataIssue::TransformIndex:return "transform-index";
        case MappingMetadataIssue::FloatIndex:return "float-index";
        case MappingMetadataIssue::DuplicateTransform:return "duplicate-transform";
        case MappingMetadataIssue::DuplicateFloat:return "duplicate-float";
    }
    return "unknown";
}
inline MappingMetadataIssue InspectMappingMetadata(const SplinePoseBinding& b){
    using I=MappingMetadataIssue;
    if(b.skeletonName.empty())return I::MissingSkeletonName;
    if(!b.transforms||b.transforms>4096||b.floats>4096)return I::TrackCount;
    if(b.blend!=0)return I::BlendUnsupported;
    if(!b.transformMap.empty()&&b.transformMap.size()!=b.transforms)return I::TransformMapCount;
    if(b.floatMap.size()!=b.floats)return I::FloatMapCount;
    std::vector<bool> transforms(4096),floats(4096);
    for(auto v:b.transformMap){
        if(v>=transforms.size())return I::TransformIndex;
        if(transforms[v])return I::DuplicateTransform;
        transforms[v]=true;
    }
    for(auto v:b.floatMap){
        if(v>=floats.size())return I::FloatIndex;
        if(floats[v])return I::DuplicateFloat;
        floats[v]=true;
    }
    return I::None;
}
enum class MappingShape {
    InvalidMetadata, InvalidTarget, SkeletonNameMismatch, FloatOutsideTarget,
    ExplicitOutsideTarget, ExplicitIdentityPrefix, ExplicitNonPrefix,
    OmittedPartial, OmittedEqual, OmittedOversized
};
struct MappingShapeReport {
    MappingShape shape=MappingShape::InvalidMetadata;
    MappingMetadataIssue issue=MappingMetadataIssue::None;
    std::size_t trackCount=0,targetBones=0,explicitBones=0,explicitFloats=0;
};
// No map is returned. A compatible shape alone is not evidence of
// source order, active graph identity, or effective Havok semantics.
inline MappingShapeReport DescribeMappingShape(const SplinePoseBinding& b,const SkeletonData& target){
    using S=MappingShape;
    MappingShapeReport out;
    out.trackCount=b.transforms;out.targetBones=target.reference.size();
    out.explicitBones=b.transformMap.size();out.explicitFloats=b.floatMap.size();
    out.issue=InspectMappingMetadata(b);
    if(out.issue!=MappingMetadataIssue::None)return out;
    if(!ValidateSkeletonSnapshot(target)){out.shape=S::InvalidTarget;return out;}
    if(b.skeletonName!=target.name){out.shape=S::SkeletonNameMismatch;return out;}
    for(auto v:b.floatMap)if(v>=target.floatNames.size()){
        out.shape=S::FloatOutsideTarget;return out;
    }
    if(b.transformMap.empty()){
        out.shape=b.transforms<out.targetBones?S::OmittedPartial:
            b.transforms==out.targetBones?S::OmittedEqual:S::OmittedOversized;
        return out;
    }
    bool prefix=true;
    for(std::size_t i=0;i<b.transformMap.size();++i){
        const auto v=b.transformMap[i];
        if(v>=out.targetBones){out.shape=S::ExplicitOutsideTarget;return out;}
        if(v!=i)prefix=false;
    }
    out.shape=prefix?S::ExplicitIdentityPrefix:S::ExplicitNonPrefix;
    return out;
}
}
