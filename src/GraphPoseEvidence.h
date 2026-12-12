#pragma once
#include "RigIdentityEvidence.h"
#include <array>
namespace ale {
// Copied numeric lanes only. The engine consumer owns the layout and
// synchronization assumptions. Graph-local pose can contain blending,
// IK and retargeting: it is NOT an isolated clip reference.
using GraphPoseLanes=std::array<float,12>;
enum class GraphPoseStatus { InvalidTarget, CountMismatch, InvalidValues, Unstable, Observed };
struct GraphPoseReport {
    GraphPoseStatus status=GraphPoseStatus::InvalidTarget;
    std::vector<DecodedTransform> bones;
    PoseComparison referenceErrors;
    std::size_t changedBones=0;
};
inline const char* GraphPoseStatusName(GraphPoseStatus s){
    switch(s){
        case GraphPoseStatus::InvalidTarget:return "invalid-target";
        case GraphPoseStatus::CountMismatch:return "count-mismatch";
        case GraphPoseStatus::InvalidValues:return "invalid-values";
        case GraphPoseStatus::Unstable:return "unstable";
        case GraphPoseStatus::Observed:return "observed";
    }
    return "unknown";
}
inline GraphPoseReport InspectGraphPose(const SkeletonData& target,
    std::span<const GraphPoseLanes> first,std::span<const GraphPoseLanes> second,
    bool sameGraphAndBuffer){
    using S=GraphPoseStatus;
    GraphPoseReport out;
    if(!ValidateSkeletonSnapshot(target)||!UniqueRigNames(target))return out;
    out.status=S::CountMismatch;
    if(first.size()!=target.reference.size()||second.size()!=first.size())return out;
    out.status=S::Unstable;
    if(!sameGraphAndBuffer)return out;
    DecodedPoseClip::Pose pose;
    pose.transforms.reserve(first.size());
    constexpr unsigned lanes[]={0,1,2,4,5,6,7,8,9,10};
    for(std::size_t i=0;i<first.size();++i){
        const auto& a=first[i];const auto& b=second[i];
        for(unsigned lane:lanes){
            if(!std::isfinite(a[lane])||!std::isfinite(b[lane])){
                out.status=S::InvalidValues;return out;
            }
            if(a[lane]!=b[lane])return out;
        }
        DecodedTransform p;
        for(unsigned k=0;k<3;++k){p.translation[k]=a[k];p.scale[k]=a[k+8];}
        double norm=0;
        for(unsigned k=0;k<4;++k){p.rotation[k]=a[k+4];norm+=p.rotation[k]*p.rotation[k];}
        if(std::abs(norm-1.)>.01){out.status=S::InvalidValues;return out;}
        pose.transforms.push_back(p);
    }
    PoseComparison aggregate;
    if(!AccumulatePoseErrors(aggregate,0,pose,target.reference,{})){
        out.status=S::InvalidValues;return out;
    }
    std::size_t changed=0;
    DecodedPoseClip::Pose one;one.transforms.resize(1);
    for(std::size_t i=0;i<pose.transforms.size();++i){
        one.transforms[0]=pose.transforms[i];
        PoseComparison error;
        if(!AccumulatePoseErrors(error,0,one,
            std::span<const DecodedTransform>(target.reference).subspan(i,1),{})){
            out.status=S::InvalidValues;return out;
        }
        if(!error.within(.01,.1,.001,0))++changed;
    }
    aggregate.frames=1;aggregate.tracks=first.size();
    out.referenceErrors=aggregate;out.changedBones=changed;
    out.bones=std::move(pose.transforms);out.status=S::Observed;
    return out;
}
}
