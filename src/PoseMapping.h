#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>
namespace ale {
// Offline pose mapping only. An omitted map is an identity candidate,
// not evidence that the target skeleton has matching bone order.
inline std::optional<std::vector<std::size_t>> ResolvePoseMapping(
    std::size_t tracks,std::size_t bones,std::span<const std::uint16_t> explicitMap,
    bool identityOrderConfirmed){
    if(!tracks||!bones||tracks>4096||bones>4096||tracks>bones)return {};
    std::vector<std::size_t> map;
    map.reserve(tracks);
    if(explicitMap.empty()){
        if(!identityOrderConfirmed||tracks!=bones)return {};
        for(std::size_t i=0;i<tracks;++i)map.push_back(i);
    }else{
        if(explicitMap.size()!=tracks)return {};
        std::vector<bool> used(bones,false);
        for(auto bone:explicitMap){
            if(bone>=bones||used[bone])return {};
            used[bone]=true;map.push_back(bone);
        }
    }
    return map;
}
}
