#pragma once
#include "PackfileView.h"
#include "InterleavedPose.h"
namespace ale {
// Offline extraction of the observed x64 little-endian type-1 layout.
// Does not interpret binding maps, annotations, or extracted motion.
inline std::optional<InterleavedPoseClip> ReadInterleavedPose(
    const std::vector<unsigned char>& bytes,const PackView& view){
    if(!view.fixups||view.extent!=bytes.size())return {};
    auto range=[&](std::size_t o,std::size_t n){
        if(o>bytes.size()||n>bytes.size()-o)return false;
        for(const auto& s:view.sections){
            const auto end=std::uint64_t(s.start)+s.local;
            if(o>=s.start&&o<=end&&n<=end-o)return true;
        }
        return false;
    };
    std::size_t a=0,count=0;
    for(const auto& obj:view.objects)
        if(obj.name=="hkaInterleavedUncompressedAnimation"){a=obj.offset;++count;}
        else if(obj.name=="hkaSplineCompressedAnimation")return {};
    if(count!=1||!range(a,0x58)||PackU32(bytes.data()+a+0x10)!=1)return {};
    auto word=[&](std::size_t off){return PackU32(bytes.data()+a+off);};
    auto real=[&](std::size_t off){float v;std::memcpy(&v,bytes.data()+off,4);return double(v);};
    InterleavedPoseClip out;
    out.duration=real(a+0x14);out.tracks=word(0x18);out.floatTracks=word(0x1c);
    const auto nt=word(0x40),nf=word(0x50);
    if(!std::isfinite(out.duration)||out.duration<=0||!out.tracks||out.tracks>4096||
       out.floatTracks>4096||nt%out.tracks||nt>1000000)return {};
    out.frames=nt/out.tracks;
    if(out.frames<2||std::uint64_t(out.frames)*out.floatTracks!=nf||nf>1000000)return {};
    auto array=[&](std::size_t field,std::size_t size)->std::optional<std::size_t>{
        std::optional<std::size_t> target;
        for(const auto& edge:view.pointers)if(edge.source==a+field){
            if(target)return {};
            target=edge.target;
        }
        // Serialized array pointer fields must be empty; use only the
        // validated file-relative fixup, never a serialized address.
        if(!std::all_of(bytes.begin()+a+field,bytes.begin()+a+field+8,
            [](unsigned char b){return b==0;}))return {};
        if(!size)return target?std::nullopt:std::optional<std::size_t>{0};
        if(!target||!range(*target,size)||*target%4)return {};
        if(*target<a+0x58&&a<*target+size)return {};
        return target;
    };
    const auto t=array(0x38,std::size_t(nt)*48),f=array(0x48,std::size_t(nf)*4);
    if(!t||!f||(nf&&*t<*f+std::size_t(nf)*4&&*f<*t+std::size_t(nt)*48))return {};
    out.transforms.reserve(nt);out.floats.reserve(nf);
    for(std::size_t i=0;i<nt;++i){
        const auto o=*t+i*48;DecodedTransform v;
        for(unsigned j=0;j<3;++j){
            v.translation[j]=real(o+4*j);v.scale[j]=real(o+32+4*j);
            if(!std::isfinite(v.translation[j])||!std::isfinite(v.scale[j]))return {};
        }
        for(unsigned j=0;j<4;++j)v.rotation[j]=real(o+16+4*j);
        auto q=NormalizeQuaternion(v.rotation);if(!q)return {};
        v.rotation=*q;out.transforms.push_back(v);
    }
    for(std::size_t i=0;i<nf;++i){
        const auto v=real(*f+4*i);if(!std::isfinite(v))return {};
        out.floats.push_back(v);
    }
    return out;
}
}
