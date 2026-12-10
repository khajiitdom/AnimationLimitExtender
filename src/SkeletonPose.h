#pragma once
#include "DecodedPose.h"
#include "PoseMapping.h"
namespace ale {
// Assemble an offline skeleton-local pose. Unanimated bones retain their
// reference transforms. No engine objects or native ownership are involved.
inline std::optional<DecodedPoseClip::Pose> AssembleSkeletonPose(
    const DecodedPoseClip::Pose& sampled,
    std::span<const DecodedTransform> reference,
    std::span<const std::uint16_t> explicitMap,
    bool identityOrderConfirmed){
    auto mapping=ResolvePoseMapping(sampled.transforms.size(),reference.size(),
                                    explicitMap,identityOrderConfirmed);
    if(!mapping||sampled.floats.size()>4096)return {};
    auto checked=[](DecodedTransform t)->std::optional<DecodedTransform>{
        for(double v:t.translation)if(!std::isfinite(v))return {};
        for(double v:t.scale)if(!std::isfinite(v))return {};
        auto q=NormalizeQuaternion(t.rotation);
        if(!q)return {};
        t.rotation=*q;
        return t;
    };
    DecodedPoseClip::Pose out;
    out.transforms.reserve(reference.size());
    for(const auto& t:reference){
        auto v=checked(t);if(!v)return {};
        out.transforms.push_back(*v);
    }
    for(std::size_t i=0;i<mapping->size();++i){
        auto v=checked(sampled.transforms[i]);if(!v)return {};
        out.transforms[(*mapping)[i]]=*v;
    }
    for(double v:sampled.floats)if(!std::isfinite(v))return {};
    out.floats=sampled.floats;
    return out;
}
}
