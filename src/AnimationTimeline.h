#pragma once
#include "DecodedPose.h"
#include <string>
#include <span>
namespace ale {
// Portable timeline of already decoded animation annotations.
// Forward intervals use (from,to]; time-zero events occur on loop entry.
struct AnimationEvent {double time;std::string name;};
inline std::optional<std::vector<AnimationEvent>> CollectAnimationEvents(
    std::span<const AnimationEvent> events,double duration,double from,double to,bool wrapped){
    if(!std::isfinite(duration)||duration<=0||!std::isfinite(from)||
       !std::isfinite(to)||from<0||to<0||from>duration||to>duration||
       (!wrapped&&to<from)||events.size()>100000)return {};
    double last=-1;
    for(const auto& e:events){
        if(!std::isfinite(e.time)||e.time<0||e.time>duration||
           e.time<last||e.name.empty()||e.name.size()>4096)return {};
        last=e.time;
    }
    std::vector<AnimationEvent> out;
    for(const auto& e:events)
        if(e.time>from&&(wrapped||e.time<=to))out.push_back(e);
    if(wrapped)for(const auto& e:events)if(e.time<=to)out.push_back(e);
    return out;
}
// Translation-only reference-frame displacement in source coordinates.
// Rotation-aware composition and actual HKX extraction are separate work.
inline std::optional<Vec3> ReferenceTranslationDelta(
    const Vec3& from,const Vec3& to,
    const Vec3& start,const Vec3& end,bool wrapped){
    Vec3 out{};
    for(unsigned i=0;i<3;++i){
        if(!std::isfinite(from[i])||!std::isfinite(to[i])||
           !std::isfinite(start[i])||!std::isfinite(end[i]))return {};
        out[i]=wrapped?(end[i]-from[i])+(to[i]-start[i]):to[i]-from[i];
        if(!std::isfinite(out[i]))return {};
    }
    return out;
}
}
