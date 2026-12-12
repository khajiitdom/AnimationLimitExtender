#pragma once
#include "MappingSemantics.h"
#include "PlaybackSessionTable.h"
namespace ale {
// Owned numeric transport buffers, NOT an hkQsTransform layout or
// native graph ABI. No engine pointers, native calls or graph writes.
struct PrivatePoseBuffer {
    struct Bone {
        std::array<float,3> translation{},scale{1,1,1};
        std::array<float,4> rotation{0,0,0,1};
        bool operator==(const Bone&)const=default;
    };
    std::vector<Bone> bones;
    std::vector<float> floats;
    bool operator==(const PrivatePoseBuffer&)const=default;
    void swap(PrivatePoseBuffer& other)noexcept{
        bones.swap(other.bones);floats.swap(other.floats);
    }
};
enum class PrivatePoseStatus {
    Applied, InvalidTarget, InvalidMapping, InvalidFrame, StaleTicket
};
struct PrivatePoseResult {
    PrivatePoseStatus status=PrivatePoseStatus::InvalidFrame;
    std::size_t bonesWritten=0,floatsWritten=0,lockedTranslationsPreserved=0;
};
inline bool ValidPrivateBone(const PrivatePoseBuffer::Bone& bone){
    for(float v:bone.translation)if(!std::isfinite(v))return false;
    for(float v:bone.scale)if(!std::isfinite(v))return false;
    double norm=0;
    for(float v:bone.rotation){
        if(!std::isfinite(v))return false;
        norm+=double(v)*v;
    }
    return std::abs(norm-1.)<=.001;
}
// Explicit expected channel order must be supplied by an independently
// admitted binding. Never infer a map from the frame or skeleton count.
// Preserve locked translations as an experimental local policy only;
// actual Havok lock semantics require separate verification.
inline PrivatePoseResult StagePrivatePose(const PlaybackFrame& frame,
    const SplinePoseBinding& binding,const SkeletonData& target,
    const PrivatePoseBuffer& before,PrivatePoseBuffer& staged){
    using S=PrivatePoseStatus;
    PrivatePoseResult out;
    out.status=S::InvalidTarget;
    if(!ValidateSkeletonSnapshot(target)||before.bones.size()!=target.reference.size()||
       before.floats.size()!=target.referenceFloats.size()||
       !std::all_of(before.bones.begin(),before.bones.end(),ValidPrivateBone)||
       !std::all_of(before.floats.begin(),before.floats.end(),[](float v){return std::isfinite(v);}))return out;
    out.status=S::InvalidMapping;
    const auto shape=DescribeMappingShape(binding,target).shape;
    if(shape!=MappingShape::ExplicitIdentityPrefix&&shape!=MappingShape::ExplicitNonPrefix)return out;
    out.status=S::InvalidFrame;
    if(!std::isfinite(frame.time)||frame.time<0||
       frame.bones.size()!=binding.transformMap.size()||
       frame.floats.size()!=binding.floatMap.size())return out;
    auto next=before;
    std::size_t locked=0;
    for(std::size_t i=0;i<frame.bones.size();++i){
        const auto& src=frame.bones[i];
        if(src.index!=binding.transformMap[i])return out;
        PrivatePoseBuffer::Bone value{src.translation,src.scale,src.rotation};
        if(!ValidPrivateBone(value))return out;
        if(target.lockTranslation[src.index]){
            value.translation=before.bones[src.index].translation;++locked;
        }
        next.bones[src.index]=value;
    }
    for(std::size_t i=0;i<frame.floats.size();++i){
        const auto& src=frame.floats[i];
        if(src.index!=binding.floatMap[i]||!std::isfinite(src.value))return out;
        next.floats[src.index]=src.value;
    }
    // Commit a complete owned buffer only after all channels validate.
    // Events and raw motion are deliberately not consumed.
    staged.swap(next);
    out.status=S::Applied;out.bonesWritten=frame.bones.size();
    out.floatsWritten=frame.floats.size();out.lockedTranslationsPreserved=locked;
    return out;
}
// Single-threaded simulator contract. Caller supplies the matching target,
// binding and logical ticket; not an authorization mechanism for the engine.
// A stale/forged pending frame cannot change the destination or clock.
inline PrivatePoseResult ApplyPreparedPrivatePose(PlaybackSessionTable& table,
    const PlaybackSessionTable::PreparedFrame& prepared,
    const PlaybackSessionTable::Ticket& expected,
    const SplinePoseBinding& binding,const SkeletonData& target,PrivatePoseBuffer& destination){
    if(!prepared.frame||prepared.ticket!=expected)
        return {PrivatePoseStatus::StaleTicket};
    PrivatePoseBuffer staged;
    auto result=StagePrivatePose(*prepared.frame,binding,target,destination,staged);
    if(result.status!=PrivatePoseStatus::Applied)return result;
    if(!table.acknowledge(prepared,true))return {PrivatePoseStatus::StaleTicket};
    destination.swap(staged);
    return result;
}
}
