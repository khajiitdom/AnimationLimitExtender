#pragma once
#include "SnapshotPoseAdapter.h"
#include "ActiveMappingEvidence.h"
namespace ale {
// Read-only evidence. Full weight bytes in one control never prove
// absence of other controls, blending, IK or retargeting.
struct ControlWeightEvidence {
    bool valid=false;
    std::size_t zero=0,partial=0,full=0;
};
inline ControlWeightEvidence InspectControlWeights(std::span<const std::uint8_t> weights,
    std::size_t expected,bool stable){
    ControlWeightEvidence out;
    if(!stable||expected>4096||weights.size()!=expected)return out;
    out.valid=true;
    for(auto weight:weights){
        if(weight==0)++out.zero;
        else if(weight==255)++out.full;
        else ++out.partial;
    }
    return out;
}
enum class BlendEvidence { Normal, Additive, Unknown };
inline BlendEvidence DescribeBlend(unsigned hint){
    return hint==0?BlendEvidence::Normal:hint==1?BlendEvidence::Additive:BlendEvidence::Unknown;
}
inline const char* BlendEvidenceName(BlendEvidence b){
    switch(b){
        case BlendEvidence::Normal:return "normal";
        case BlendEvidence::Additive:return "additive";
        case BlendEvidence::Unknown:return "unknown";
    }
    return "unknown";
}
struct SnapshotLifetime {
    std::uintptr_t character=0,setup=0,behavior=0,skeleton=0,pose=0;
    std::int32_t count=0;
    std::int16_t lod=0,lodTracks=0;
    bool operator==(const SnapshotLifetime&)const=default;
};
inline bool StableSnapshotLifetime(const SnapshotLifetime& first,const SnapshotLifetime& second){
    return first.character&&first.setup&&first.behavior&&first.skeleton&&first.pose&&
        first.count>0&&first.count<=4096&&first==second;
}
// Deliberately unsynchronized comparison: compare one raw clip midpoint
// with the copied graph baseline at proposed indices. No match threshold,
// assignment search, effective-map conclusion or playback authorization.
struct IndexedBaselineEvidence {
    bool compared=false,hypothesis=false;
    std::size_t comparedBones=0,lockedBones=0;
    PoseComparison deltas;
};
inline IndexedBaselineEvidence CompareIndexedBaseline(const SplineClip& clip,
    const SplinePoseBinding& binding,const SkeletonData& target,const GraphPoseReport& graph,
    const SnapshotAdapterReport& adapter){
    IndexedBaselineEvidence out;
    if(adapter.status!=SnapshotAdapterStatus::Passed||adapter.samples!=5||
       graph.status!=GraphPoseStatus::Observed||graph.bones.size()!=target.reference.size()||
       !ValidateSkeletonSnapshot(target))return out;
    const auto shape=DescribeMappingShape(binding,target).shape;
    const bool omitted=shape==MappingShape::OmittedPartial||shape==MappingShape::OmittedEqual;
    if(omitted!=adapter.hypothesis||
       (!omitted&&shape!=MappingShape::ExplicitIdentityPrefix&&shape!=MappingShape::ExplicitNonPrefix))return out;
    auto raw=clip.sample(clip.duration*.5);
    if(!raw||raw->transforms.size()!=binding.transforms)return out;
    std::vector<DecodedTransform> expected;
    for(std::size_t i=0;i<binding.transforms;++i){
        const auto index=omitted?i:binding.transformMap[i];
        expected.push_back(graph.bones[index]);
        if(target.lockTranslation[index])++out.lockedBones;
    }
    raw->floats.clear();
    if(!AccumulatePoseErrors(out.deltas,0,*raw,expected,{}))return {};
    out.compared=true;out.hypothesis=omitted;out.comparedBones=expected.size();
    out.deltas.frames=1;out.deltas.tracks=expected.size();
    return out;
}
}
