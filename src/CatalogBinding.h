#pragma once
#include "PackfileView.h"
#include "SplineValidation.h"
#include <memory>
#include <optional>
namespace ale {
// Structural validation only. Compressed bitstream semantics, skeleton
// compatibility and native virtual dispatch are deliberately NOT certified.
struct BindingLayout {
    std::size_t blockOffsets=0,floatOffsets=0,compressed=0,transforms=0,floats=0;
    std::uint32_t frames=0,blocks=0,mask=0,compressedBytes=0;
    bool implicitTransformMap=false;
};
enum class BindingLayoutPolicy { ExplicitOnly, OfflineInspection };
enum class BindingLayoutIssue { None, Metadata, ScalarMismatch, Timing, Arrays, Mapping, Overlap, BlockRange };
inline std::optional<BindingLayout> CheckBindingLayout(const PackRelocated& p,const PackView& parsed,
    BindingLayoutPolicy policy=BindingLayoutPolicy::ExplicitOnly,BindingLayoutIssue* issue=nullptr){
    if(issue)*issue=BindingLayoutIssue::None;
    auto fail=[&](BindingLayoutIssue why)->std::optional<BindingLayout>{
        if(issue)*issue=why;
        return {};
    };
    auto range=[&](std::size_t off,std::size_t n){
        if(off>p.bytes.size()||n>p.bytes.size()-off)return false;
        for(const auto& sec:parsed.sections){
            const auto end=std::uint64_t(sec.start)+sec.local;
            if(off>=sec.start&&off<=end&&n<=end-off)return true;
        }
        return false;
    };
    if(!parsed.fixups||!p.linked||(p.type!=3&&p.type!=5)||!p.tracks||
        p.tracks>4096||p.floatTracks>4096||p.blend>1||
        !range(p.animation,0xb0)||!range(p.binding,0x48))return fail(BindingLayoutIssue::Metadata);
    const auto* a=p.bytes.data()+p.animation;
    const auto* b=p.bytes.data()+p.binding;
    if(PackU32(a+0x10)!=p.type||PackU32(a+0x18)!=p.tracks||
       PackU32(a+0x1c)!=p.floatTracks||PackU32(b+0x28)!=p.transformMap||
       PackU32(b+0x38)!=p.floatMap||b[0x40]!=p.blend)return fail(BindingLayoutIssue::ScalarMismatch);
    float duration=0,bd=0,bi=0,fd=0;
    std::memcpy(&duration,a+0x14,4);std::memcpy(&bd,a+0x48,4);
    std::memcpy(&bi,a+0x4c,4);std::memcpy(&fd,a+0x50,4);
    if(duration!=p.duration)return fail(BindingLayoutIssue::ScalarMismatch);
    BindingLayout out;
    out.frames=PackU32(a+0x38);out.blocks=PackU32(a+0x3c);
    out.mask=PackU32(a+0x44);out.compressedBytes=PackU32(a+0xa0);
    if(out.blocks>100000||!out.compressedBytes||
       !SplineTimingValid(out.frames,out.blocks,PackU32(a+0x40),duration,bd,bi,fd)||
       PackU32(a+0x60)!=out.blocks||PackU32(a+0x70)!=out.blocks)return fail(BindingLayoutIssue::Timing);
    auto edge=[&](std::size_t field,std::size_t n,std::size_t align,std::size_t& target){
        auto it=p.edges.find(field);
        if(!n)return it==p.edges.end();
        if(it==p.edges.end()||!range(it->second,n)||
           reinterpret_cast<std::uintptr_t>(p.bytes.data()+it->second)%align)return false;
        std::uintptr_t ptr=0;
        if(!range(field,sizeof(ptr)))return false;
        std::memcpy(&ptr,p.bytes.data()+field,sizeof(ptr));
        if(ptr!=reinterpret_cast<std::uintptr_t>(p.bytes.data()+it->second))return false;
        target=it->second;return true;
    };
    std::size_t animationLink=0;
    if(!edge(p.binding+0x18,0xb0,8,animationLink)||animationLink!=p.animation||
       !edge(p.animation+0x58,std::size_t(out.blocks)*4,4,out.blockOffsets)||
       !edge(p.animation+0x68,std::size_t(out.blocks)*4,4,out.floatOffsets)||
       !edge(p.animation+0x98,out.compressedBytes,16,out.compressed))return fail(BindingLayoutIssue::Arrays);
    // Real corpus files can omit transform maps. Recognize this only
    // for offline inspection; no inferred skeleton mapping is certified.
    out.implicitTransformMap=p.transformMap==0;
    const bool transformSupported=p.transformMap==p.tracks||
        (policy==BindingLayoutPolicy::OfflineInspection&&out.implicitTransformMap);
    if(!transformSupported||p.floatMap!=p.floatTracks||
       !edge(p.binding+0x20,std::size_t(p.transformMap)*2,2,out.transforms)||
       !edge(p.binding+0x30,std::size_t(p.floatMap)*2,2,out.floats))return fail(BindingLayoutIssue::Mapping);
    // Separate storage regions must not overlap. This is a conservative
    // structural check, not a compressed spline decoder.
    struct Region { std::size_t start, size; };
    const Region regions[]={
        {p.animation,0xb0},{p.binding,0x48},
        {out.blockOffsets,std::size_t(out.blocks)*4},
        {out.floatOffsets,std::size_t(out.blocks)*4},
        {out.compressed,out.compressedBytes},
        {out.transforms,std::size_t(p.transformMap)*2},
        {out.floats,std::size_t(p.floatMap)*2}
    };
    for(std::size_t i=0;i<7;++i){
        if(!regions[i].size)continue;
        for(std::size_t j=i+1;j<7;++j){
            if(!regions[j].size)continue;
            const auto& x=regions[i];const auto& y=regions[j];
            if(x.start<y.start+y.size&&y.start<x.start+x.size)return fail(BindingLayoutIssue::Overlap);
        }
    }
    for(std::uint32_t i=0;i<out.blocks;++i){
        const auto begin=PackU32(p.bytes.data()+out.blockOffsets+4ULL*i);
        const auto end=i+1<out.blocks?PackU32(p.bytes.data()+out.blockOffsets+4ULL*(i+1)):out.compressedBytes;
        const auto relative=PackU32(p.bytes.data()+out.floatOffsets+4ULL*i);
        if(!SplineBlockValid(begin,end,out.compressedBytes,out.mask,p.tracks,p.floatTracks,relative))return fail(BindingLayoutIssue::BlockRange);
    }
    return out;
}
// Lease retains the entire immutable payload and its checked offsets.
// No vptr, no native control ownership, no raw pointer exported.
template<class Payload>
struct BindingLease {
    std::shared_ptr<const Payload> owner;
    BindingLayout layout;
    explicit operator bool()const noexcept{return bool(owner);}
};
}
