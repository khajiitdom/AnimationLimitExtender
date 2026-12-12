#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <limits>
#include <vector>
namespace ale {
// Numeric clock evidence only. These fields have different meanings in
// cropped, looping, mirrored or time-warped clips. Equal values do not
// identify a sample timestamp or prove the producer's output layout.
struct ClipClockFields {
    float duration=0,localTime=0,time=0,controlTime=0,
        cropStart=0,cropEnd=0,startTime=0,speed=0,enforcedDuration=0;
    std::uint8_t mode=0,flags=0;
    std::int32_t bufferSize=0,echoBufferSize=0;
    bool operator==(const ClipClockFields&)const=default;
};
enum class ClipClockStatus { Invalid, Unstable, Observed };
struct ClipClockReport {
    ClipClockStatus status=ClipClockStatus::Invalid;
    double controlVsLocal=0,controlVsTime=0;
    bool controlInDuration=false;
};
inline ClipClockReport InspectClipClock(const ClipClockFields& a,const ClipClockFields& b,bool stableLinks){
    ClipClockReport out;
    for(auto x:{a.duration,a.localTime,a.time,a.controlTime,a.cropStart,a.cropEnd,a.startTime,a.speed,a.enforcedDuration,
                b.duration,b.localTime,b.time,b.controlTime,b.cropStart,b.cropEnd,b.startTime,b.speed,b.enforcedDuration})
        if(!std::isfinite(x))return out;
    if(a.duration<=0||a.mode>3||a.cropStart<0||a.cropEnd<0||a.bufferSize<0||a.echoBufferSize<0)return out;
    if(!stableLinks||a!=b){out.status=ClipClockStatus::Unstable;return out;}
    out.status=ClipClockStatus::Observed;
    out.controlVsLocal=double(a.controlTime)-a.localTime;
    out.controlVsTime=double(a.controlTime)-a.time;
    out.controlInDuration=a.controlTime>=0&&a.controlTime<=a.duration;
    return out;
}
// Native clip clocks are floats. Quantize the interior sample schedule
// explicitly, not by accepting arbitrary near-equal captured times.
// Endpoints remain exact and duration must itself be representable.
inline std::optional<std::vector<double>> ClipSampleSchedule(double duration,bool nativeFloatClock){
    if(!std::isfinite(duration)||duration<=0)return {};
    if(nativeFloatClock&&(duration>double((std::numeric_limits<float>::max)())||
        double(static_cast<float>(duration))!=duration))return {};
    std::vector<double> out;
    for(double fraction:{0.,.125,.25,.5,.75,.875,1.}){
        double t=duration*fraction;
        if(nativeFloatClock)t=static_cast<float>(t);
        if(!std::isfinite(t)||(!out.empty()&&t<=out.back()))return {};
        out.push_back(t);
    }
    if(out.front()!=0||out.back()!=duration)return {};
    return out;
}
}
