#pragma once
#include "PackfileView.h"
#include "ReferenceFrameTrack.h"
namespace ale {
// Read serialized default reference frames, retaining the original axes.
// No engine objects, pointer relocation or coordinate conversion.
struct ExtractedReferenceFrame {
    std::array<float,4> up{},forward{};
    ReferenceFrameTrack track;
};
inline std::optional<ExtractedReferenceFrame> ReadReferenceFrame(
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
    std::size_t a=0,r=0,na=0,nr=0;
    for(const auto& obj:view.objects){
        if(obj.name=="hkaSplineCompressedAnimation"||
           obj.name=="hkaInterleavedUncompressedAnimation"){a=obj.offset;++na;}
        if(obj.name=="hkaDefaultAnimatedReferenceFrame"){r=obj.offset;++nr;}
    }
    if(na!=1||nr!=1||!range(a,0x28)||!range(r,0x50)||
       (a<r+0x50&&r<a+0x28))return {};
    auto real=[&](std::size_t o){float v;std::memcpy(&v,bytes.data()+o,4);return v;};
    auto link=[&](std::size_t o)->std::optional<std::size_t>{
        if(!range(o,8)||!std::all_of(bytes.begin()+o,bytes.begin()+o+8,
            [](unsigned char b){return b==0;}))return {};
        std::optional<std::size_t> target;
        for(const auto& p:view.pointers)if(p.source==o){
            if(target)return {};
            target=p.target;
        }
        return target;
    };
    auto owner=link(a+0x20),data=link(r+0x38);
    const auto n=PackU32(bytes.data()+r+0x40);
    const auto capacity=PackU32(bytes.data()+r+0x44)&0x3fffffffu;
    if(!owner||*owner!=r||!data||n<2||n>1000000||capacity<n||
       *data%16||!range(*data,std::size_t(n)*16))return {};
    const auto end=*data+std::size_t(n)*16;
    if((*data<r+0x50&&r<end)||(*data<a+0x28&&a<end))return {};
    for(const auto& obj:view.objects)
        if(obj.offset>=*data&&obj.offset<end)return {};
    for(const auto& p:view.pointers)
        if(p.source>=*data&&p.source<end)return {};
    const double duration=real(r+0x30),animationDuration=real(a+0x14);
    if(!std::isfinite(duration)||duration<=0||!std::isfinite(animationDuration)||
       animationDuration<=0||std::abs(duration-animationDuration)>
           std::max(0.001,animationDuration*0.02))return {};
    ExtractedReferenceFrame out;
    double upLen=0,forwardLen=0,dot=0;
    for(unsigned j=0;j<4;++j){
        out.up[j]=real(r+0x10+j*4);out.forward[j]=real(r+0x20+j*4);
        if(!std::isfinite(out.up[j])||!std::isfinite(out.forward[j]))return {};
        if(j<3){upLen+=double(out.up[j])*out.up[j];
            forwardLen+=double(out.forward[j])*out.forward[j];
            dot+=double(out.up[j])*out.forward[j];}
    }
    if(std::abs(upLen-1)>0.01||std::abs(forwardLen-1)>0.01||
       std::abs(dot)>0.01)return {};
    std::vector<float> values;values.reserve(std::size_t(n)*4);
    for(std::size_t i=0;i<std::size_t(n)*4;++i)values.push_back(real(*data+i*4));
    auto track=ImportReferenceFrameSamples(values,duration);
    if(!track)return {};
    out.track=std::move(*track);return out;
}
}
