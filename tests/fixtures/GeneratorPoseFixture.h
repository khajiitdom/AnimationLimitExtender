#pragma once
#include "GeneratorPoseCapture.h"
namespace ale::test {
// Independent synthetic dense buffer, not emitted by ALE's playback adapter.
inline std::vector<std::byte> GeneratorPoseFixture(std::span<const GraphPoseLanes> pose){
    constexpr std::size_t at=48,offset=64;
    std::vector<std::byte> data(offset+pose.size()*48);
    auto put=[&]<class T>(std::size_t pos,T value){std::memcpy(data.data()+pos,&value,sizeof(value));};
    put(0,std::int32_t(data.size()));put(4,std::int32_t(3));
    put(at,std::int16_t(pose.size()));put(at+2,std::int16_t(pose.size()));
    put(at+4,std::int16_t(offset));put(at+6,std::int16_t(48));
    put(at+8,1.f);put(at+13,std::uint8_t(1));
    for(std::size_t i=0;i<pose.size();++i)
        std::memcpy(data.data()+offset+i*48,pose[i].data(),48);
    return data;
}
}
