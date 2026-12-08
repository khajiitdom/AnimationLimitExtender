#pragma once
#include <cstdint>
#include <cmath>
namespace ale {
inline bool SplineTimingValid(std::uint32_t frames,std::uint32_t blocks,std::uint32_t maxFrames,
    float duration,float blockDuration,float blockInverse,float frameDuration) noexcept {
    if(frames<2||frames>1000000||!blocks||maxFrames<2||maxFrames>256||
        !std::isfinite(duration)||duration<=0||
        !std::isfinite(blockDuration)||blockDuration<=0||
        !std::isfinite(blockInverse)||blockInverse<=0||
        !std::isfinite(frameDuration)||frameDuration<=0) return false;
    if(std::uint64_t(blocks)!=(std::uint64_t(frames)-1+maxFrames-2)/(maxFrames-1))return false;
    return std::abs(double(frameDuration)*(frames-1)/duration-1.0)<0.02 &&
        std::abs(double(blockDuration)*blockInverse-1.0)<0.02 &&
        std::abs(double(frameDuration)*(maxFrames-1)/blockDuration-1.0)<0.02;
}
inline bool SplineBlockValid(std::uint32_t begin,std::uint32_t end,std::uint32_t size,
    std::uint32_t mask,std::uint32_t tracks,std::uint32_t floats,std::uint32_t relative) noexcept {
    if(begin>=end||end>size||mask>end-begin||
        std::uint64_t(tracks)*4+floats>mask||relative>end-begin)return false;
    return !floats || (relative>=mask && relative<end-begin);
}
}
