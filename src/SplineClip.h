#pragma once
#include "SplineBlockDecode.h"
#include "CatalogBinding.h"
namespace ale {
// Offline whole-clip time sampling. Adjacent blocks share one keyframe.
// Exact internal boundaries select the next block. No engine playback claim.
struct SplineClip {
    double duration=0;
    std::uint32_t frames=0,maxFrames=0;
    std::vector<DecodedPoseClip> blocks;
    std::optional<DecodedPoseClip::Pose> sample(double time)const{
        if(!std::isfinite(duration)||duration<=0||!std::isfinite(time)||
           time<0||time>duration||frames<2||maxFrames<2||maxFrames>256||
           blocks.empty())return {};
        const auto stride=maxFrames-1;
        if(blocks.size()!=(std::uint64_t(frames)-1+stride-1)/stride)return {};
        const double frame=(time/duration)*double(frames-1);
        const auto i=std::min(std::size_t(frame/stride),blocks.size()-1);
        const auto first=std::uint64_t(i)*stride;
        const auto span=std::min<std::uint64_t>(stride,frames-1-first);
        if(blocks[i].duration!=double(span))return {};
        return blocks[i].sample(std::clamp(frame-double(first),0.0,double(span)));
    }
};
inline std::optional<SplineClip> ReadSplineClip(const PackRelocated& pack,
    const PackView& parsed){
    auto layout=CheckBindingLayout(pack,parsed,BindingLayoutPolicy::OfflineInspection);
    if(!layout)return {};
    SplineClip out;
    out.duration=pack.duration;out.frames=layout->frames;
    out.maxFrames=PackU32(pack.bytes.data()+pack.animation+0x40);
    // Bound retained decoded storage; do not silently drop a block.
    std::uint64_t scalarControls=0;
    out.blocks.reserve(layout->blocks);
    for(std::uint32_t i=0;i<layout->blocks;++i){
        const auto begin=PackU32(pack.bytes.data()+layout->blockOffsets+4ULL*i);
        const auto end=i+1<layout->blocks?
            PackU32(pack.bytes.data()+layout->blockOffsets+4ULL*(i+1)):layout->compressedBytes;
        const auto floatEnd=pack.floatTracks?
            PackU32(pack.bytes.data()+layout->floatOffsets+4ULL*i):end-begin;
        const auto first=std::uint64_t(i)*(out.maxFrames-1);
        const auto span=std::min<std::uint64_t>(out.maxFrames-1,out.frames-1-first);
        auto block=DecodeSplineBlock(std::span<const unsigned char>(
            pack.bytes.data()+layout->compressed+begin,end-begin),
            pack.tracks,pack.floatTracks,layout->mask,floatEnd,double(span));
        if(!block)return {};
        auto count=[&](const auto& curves){
            for(const auto& c:curves)if(c)scalarControls+=c->knots.size()+c->controls.size();
        };
        for(const auto& t:block->tracks){
            count(t.translation);count(t.rotation);count(t.scale);
        }
        for(const auto& c:block->floats)scalarControls+=c.knots.size()+c.controls.size();
        if(scalarControls>8000000 || std::uint64_t(i+1)*pack.tracks>100000)return {};
        out.blocks.push_back(std::move(*block));
    }
    return out;
}
}
