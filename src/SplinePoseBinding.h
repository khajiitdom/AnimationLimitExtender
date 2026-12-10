#pragma once
#include "SplineClip.h"
#include "SkeletonPose.h"
#include <string_view>
namespace ale {
// Offline binding metadata. Omitted transforms require independent evidence
// of bone order; a matching skeleton name alone is insufficient.
struct SplinePoseBinding {
    std::size_t transforms=0,floats=0;
    std::vector<std::uint16_t> transformMap,floatMap;
    std::string skeletonName;
    unsigned blend=0;
};
inline std::optional<SplinePoseBinding> ReadSplinePoseBinding(
    const PackRelocated& pack,const PackView& parsed){
    auto layout=CheckBindingLayout(pack,parsed,BindingLayoutPolicy::OfflineInspection);
    if(!layout)return {};
    SplinePoseBinding out;
    out.transforms=pack.tracks;out.floats=pack.floatTracks;out.blend=pack.blend;
    auto readMap=[&](std::size_t offset,std::size_t count,auto& map){
        std::vector<bool> used(4096,false);
        for(std::size_t i=0;i<count;++i){
            const auto* b=pack.bytes.data()+offset+i*2;
            const auto v=std::uint16_t(unsigned(b[0])|(unsigned(b[1])<<8));
            if(v>=used.size()||used[v])return false;
            used[v]=true;map.push_back(v);
        }
        return true;
    };
    if(!readMap(layout->transforms,pack.transformMap,out.transformMap)||
       !readMap(layout->floats,pack.floatMap,out.floatMap))return {};
    auto it=pack.edges.find(pack.binding+0x10);
    if(it!=pack.edges.end()){
        const auto offset=it->second;
        bool found=false;
        for(const auto& s:parsed.sections){
            const auto end=std::uint64_t(s.start)+s.local;
            if(offset<s.start||offset>=end||end>pack.bytes.size())continue;
            const auto* first=pack.bytes.data()+offset;
            const auto* stop=pack.bytes.data()+std::min<std::uint64_t>(end,offset+4097);
            const auto* z=std::find(first,stop,0);
            if(z==stop)return {};
            out.skeletonName.assign(reinterpret_cast<const char*>(first),
                reinterpret_cast<const char*>(z));
            found=true;break;
        }
        if(!found)return {};
    }
    return out;
}
// Caller must provide reference transforms and float defaults from an
// independently verified target skeleton. No assumption about skeleton
// identity based on track count. Additive clips are deliberately rejected.
inline std::optional<DecodedPoseClip::Pose> SampleBoundSplinePose(
    const SplineClip& clip,const SplinePoseBinding& binding,double time,
    std::span<const DecodedTransform> reference,std::span<const double> referenceFloats,
    std::string_view targetSkeletonName,bool identityOrderConfirmed){
    if(binding.blend!=0||binding.skeletonName.empty()||
       binding.skeletonName!=targetSkeletonName||
       binding.floats!=binding.floatMap.size()||referenceFloats.size()>4096)return {};
    auto sampled=clip.sample(time);
    if(!sampled||sampled->transforms.size()!=binding.transforms||
       sampled->floats.size()!=binding.floats)return {};
    auto pose=AssembleSkeletonPose(*sampled,reference,binding.transformMap,identityOrderConfirmed);
    if(!pose)return {};
    pose->floats.assign(referenceFloats.begin(),referenceFloats.end());
    for(double v:pose->floats)if(!std::isfinite(v))return {};
    std::vector<bool> used(pose->floats.size(),false);
    for(std::size_t i=0;i<binding.floats;++i){
        const auto slot=binding.floatMap[i];
        if(slot>=used.size()||used[slot])return {};
        used[slot]=true;pose->floats[slot]=sampled->floats[i];
    }
    return pose;
}
}
