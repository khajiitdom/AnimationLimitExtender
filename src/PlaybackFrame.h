#pragma once
#include "SplinePlayback.h"
#include <limits>
namespace ale {
// Sparse, portable output for a future graph adapter. These are numeric
// values, NOT hkQsTransform objects or a native ABI. No blending, lock
// translation handling, event dispatch or world-space root motion.
struct PlaybackFrame {
    struct Bone {
        std::uint16_t index=0;
        std::array<float,3> translation{},scale{};
        std::array<float,4> rotation{};
    };
    struct FloatSlot {std::uint16_t index=0;float value=0;};
    double time=0;
    unsigned loops=0;
    bool finished=false;
    std::vector<Bone> bones;
    std::vector<FloatSlot> floats;
    std::vector<AnimationEvent> projectedEvents;
    std::optional<ReferenceFrameSample> rawMotionDelta;
};
inline std::optional<PlaybackFrame> MakePlaybackFrame(
    const SplinePlaybackStep& step,const SplinePoseBinding& binding,
    const SkeletonData& target){
    if(binding.blend!=0||binding.skeletonName!=target.name||
       step.pose.transforms.size()!=target.reference.size()||
       step.pose.floats.size()!=target.referenceFloats.size()||
       binding.floats!=binding.floatMap.size()||target.referenceFloats.size()>4096)return {};
    // The session has already validated named/source-rig order. This
    // helper requires explicit indices (including materialized identity).
    auto map=ResolvePoseMapping(binding.transforms,target.reference.size(),
        binding.transformMap,false);
    if(!map)return {};
    PlaybackFrame out;out.time=step.time;out.loops=step.loops;out.finished=step.finished;
    auto convert=[](double x,float& dst){
        if(!std::isfinite(x)||std::abs(x)>(std::numeric_limits<float>::max)())return false;
        dst=static_cast<float>(x);return std::isfinite(dst);
    };
    out.bones.reserve(map->size());
    for(auto index:*map){
        const auto& t=step.pose.transforms[index];
        auto q=NormalizeQuaternion(t.rotation);if(!q)return {};
        PlaybackFrame::Bone bone;bone.index=static_cast<std::uint16_t>(index);
        for(unsigned i=0;i<3;++i)
            if(!convert(t.translation[i],bone.translation[i])||
               !convert(t.scale[i],bone.scale[i]))return {};
        for(unsigned i=0;i<4;++i)
            if(!convert((*q)[i],bone.rotation[i]))return {};
        out.bones.push_back(bone);
    }
    std::vector<bool> used(target.referenceFloats.size(),false);
    for(auto index:binding.floatMap){
        if(index>=used.size()||used[index])return {};
        used[index]=true;
        PlaybackFrame::FloatSlot slot;slot.index=index;
        if(!convert(step.pose.floats[index],slot.value))return {};
        out.floats.push_back(slot);
    }
    out.projectedEvents=step.events;out.rawMotionDelta=step.rawMotionDelta;
    return out;
}
}
