#pragma once
#include "IsolatedClipCapture.h"
#include <bit>
#include <cstddef>
#include <cstring>
namespace ale {
// Portable decoder for owned copies of the dense generator pose track.
// Layout evidence: OAR Havok.h and Animation Injector PoseTrackReader.h.
// This is not a live pointer reader, native ABI certificate or playback sink.
enum class GeneratorPoseStatus { InvalidBuffer, Unsupported, CountMismatch, Observed };
struct GeneratorPoseCopy {
    GeneratorPoseStatus status=GeneratorPoseStatus::InvalidBuffer;
    std::vector<GraphPoseLanes> bones;
    float fraction=0;
    std::size_t capacity=0;
};
inline GeneratorPoseCopy DecodeGeneratorPose(std::span<const std::byte> data,std::size_t expected){
    static_assert(std::endian::native==std::endian::little);
    static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559);
    GeneratorPoseCopy result;
    constexpr std::size_t masterSize=16,headerSize=16,poseTrack=2,qsSize=48,maxBytes=1024*1024;
    if(data.size()<masterSize||data.size()>maxBytes||!expected||expected>512)return result;
    auto read=[&]<class T>(std::size_t at){
        T x{};std::memcpy(&x,data.data()+at,sizeof(T));return x;
    };
    const auto bytes=read.template operator()<std::int32_t>(0);
    const auto tracks=read.template operator()<std::int32_t>(4);
    if(bytes<16||static_cast<std::size_t>(bytes)>data.size()||tracks<3||tracks>128)return result;
    const auto end=masterSize+static_cast<std::size_t>(tracks)*headerSize;
    if(end>static_cast<std::size_t>(bytes))return result;
    const auto at=masterSize+poseTrack*headerSize;
    const auto capacity=read.template operator()<std::int16_t>(at);
    const auto count=read.template operator()<std::int16_t>(at+2);
    const auto offset=read.template operator()<std::int16_t>(at+4);
    const auto stride=read.template operator()<std::int16_t>(at+6);
    const auto fraction=read.template operator()<float>(at+8);
    const auto flags=read.template operator()<std::uint8_t>(at+12);
    const auto type=read.template operator()<std::uint8_t>(at+13);
    if(type!=1||flags||stride!=static_cast<std::int16_t>(qsSize)||!std::isfinite(fraction)||fraction<=0){
        result.status=GeneratorPoseStatus::Unsupported;return result;
    }
    if(count<0||capacity<count||capacity>512||offset<0||
       static_cast<std::size_t>(offset)<end||
       static_cast<std::size_t>(offset)+static_cast<std::size_t>(capacity)*qsSize>static_cast<std::size_t>(bytes))
        return result;
    if(static_cast<std::size_t>(count)!=expected){result.status=GeneratorPoseStatus::CountMismatch;return result;}
    result.bones.resize(expected);
    for(std::size_t i=0;i<expected;++i){
        auto& lanes=result.bones[i];
        std::memcpy(lanes.data(),data.data()+static_cast<std::size_t>(offset)+i*qsSize,qsSize);
        double norm=0;
        for(unsigned k:{0u,1u,2u,4u,5u,6u,7u,8u,9u,10u})
            if(!std::isfinite(lanes[k]))return {};
        for(unsigned k=4;k<8;++k)norm+=double(lanes[k])*lanes[k];
        if(std::abs(norm-1.)>.01)return {};
    }
    result.fraction=fraction;result.capacity=static_cast<std::size_t>(capacity);
    result.status=GeneratorPoseStatus::Observed;return result;
}
// Evidence must describe the actual evaluation, not activation or a
// post-modification observation inferred to be isolated. Unknown is not true.
// External producer assertions are still unverified until a native adapter
// establishes them. No method here enables native publication.
struct GeneratorCaptureEvidence {
    ClipCaptureKey before{},after{};
    double timeBefore=0,timeAfter=0;
    bool actualClipConfirmed=false,sampleTimeConfirmed=false,
        isolatedBeforePostProcessing=false,borrowedOutputLifetimeConfirmed=false;
    std::uint64_t evaluationBefore=0,evaluationAfter=0;
};
inline bool AppendGeneratorPose(IsolatedClipCapture& capture,
    const IsolatedClipCapture::Ticket& ticket,ClipOutputOrigin origin,
    const GeneratorCaptureEvidence& evidence,std::size_t expectedBones,
    std::span<const std::byte> first,std::span<const std::byte> second){
    // An obsolete ticket may not invalidate the current capture.
    const bool observed=capture.awaitingObserved(ticket);
    if(!observed&&!capture.nextTime(ticket))return false;
    const auto reject=[&](){capture.invalidate(ticket);return false;};
    if(!evidence.actualClipConfirmed||!evidence.sampleTimeConfirmed||
       !evidence.isolatedBeforePostProcessing||!evidence.borrowedOutputLifetimeConfirmed)
        return reject();
    auto a=DecodeGeneratorPose(first,expectedBones),b=DecodeGeneratorPose(second,expectedBones);
    if(a.status!=GeneratorPoseStatus::Observed||b.status!=GeneratorPoseStatus::Observed||
       a.capacity!=b.capacity||a.fraction!=b.fraction)return reject();
    if(observed)return capture.appendObserved(ticket,evidence.before,evidence.after,origin,
        evidence.timeBefore,evidence.timeAfter,evidence.evaluationBefore,evidence.evaluationAfter,
        a.bones,b.bones,true);
    return capture.append(ticket,evidence.before,evidence.after,origin,
        evidence.timeBefore,evidence.timeAfter,a.bones,b.bones,true);
}
}
