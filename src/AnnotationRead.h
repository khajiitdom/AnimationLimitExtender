#pragma once
#include "PackfileView.h"
#include "AnimationTimeline.h"
namespace ale {
// File-relative annotation extraction. Preserve track identity, original
// ordering, duplicate timestamps and raw annotation text.
struct AnnotationTrack {
    std::string name;
    std::vector<AnimationEvent> events;
};
struct ExtractedAnnotations {
    double duration=0;
    std::vector<AnnotationTrack> tracks;
    std::size_t eventCount=0,outsideDuration=0;
    // Explicit in-range projection, not an assertion of Havok dispatch parity.
    std::vector<AnimationEvent> inRangeTimeline()const{
        std::vector<AnimationEvent> events;
        for(const auto& track:tracks)
            for(const auto& e:track.events)
                if(e.time>=0&&e.time<=duration)events.push_back(e);
        std::stable_sort(events.begin(),events.end(),
            [](const auto& a,const auto& b){return a.time<b.time;});
        return events;
    }
};
inline std::optional<ExtractedAnnotations> ReadAnnotations(
    const std::vector<unsigned char>& bytes,const PackView& view){
    if(!view.fixups||view.extent!=bytes.size())return {};
    auto limit=[&](std::size_t o)->std::optional<std::size_t>{
        for(const auto& s:view.sections){
            const auto end=std::uint64_t(s.start)+s.local;
            if(o>=s.start&&o<end&&end<=bytes.size())return std::size_t(end);
        }
        return {};
    };
    auto range=[&](std::size_t o,std::size_t n){
        auto end=limit(o);return end&&n<=*end-o;
    };
    std::size_t a=0,count=0;
    for(const auto& obj:view.objects)
        if(obj.name=="hkaSplineCompressedAnimation"||
           obj.name=="hkaInterleavedUncompressedAnimation"){a=obj.offset;++count;}
    if(count!=1||!range(a,0x38))return {};
    const auto type=PackU32(bytes.data()+a+0x10);
    if(type!=1&&type!=5)return {};
    std::map<std::size_t,std::size_t> links;
    for(const auto& p:view.pointers)
        if(!links.emplace(p.source,p.target).second)return {};
    auto zero=[&](std::size_t o){
        return range(o,8)&&std::all_of(bytes.begin()+o,bytes.begin()+o+8,
            [](unsigned char c){return c==0;});
    };
    auto array=[&](std::size_t field,std::size_t stride,std::size_t maximum)
        ->std::optional<std::pair<std::size_t,std::size_t>>{
        if(!range(field,16)||!zero(field))return {};
        const auto n=PackU32(bytes.data()+field+8);
        const auto cap=PackU32(bytes.data()+field+12)&0x3fffffffu;
        auto it=links.find(field);
        if(n>maximum||cap<n)return {};
        if(!n){
            if(it!=links.end())return {};
            return std::pair<std::size_t,std::size_t>{0,0};
        }
        if(it==links.end()||it->second%8||!range(it->second,n*stride))return {};
        return std::pair<std::size_t,std::size_t>{it->second,n};
    };
    auto stringAt=[&](std::size_t field,bool emptyAllowed)->std::optional<std::string>{
        if(!zero(field))return {};
        auto it=links.find(field);
        if(it==links.end()){
            if(emptyAllowed)return std::string{};
            return {};
        }
        auto end=limit(it->second);if(!end)return {};
        const auto stop=std::min(*end,it->second+4097);
        const auto* first=bytes.data()+it->second;
        const auto* last=bytes.data()+stop;
        const auto* z=std::find(first,last,0);
        if(z==last||(!emptyAllowed&&z==first))return {};
        return std::string(reinterpret_cast<const char*>(first),
                           reinterpret_cast<const char*>(z));
    };
    auto real=[&](std::size_t o){float v;std::memcpy(&v,bytes.data()+o,4);return double(v);};
    ExtractedAnnotations out;out.duration=real(a+0x14);
    if(!std::isfinite(out.duration)||out.duration<=0)return {};
    auto tracks=array(a+0x28,24,4096);if(!tracks)return {};
    // Ensure the fixed records do not alias other fixed records.
    std::map<std::size_t,std::size_t> regions;
    auto region=[&](std::size_t start,std::size_t size){
        if(!size)return true;
        auto it=regions.lower_bound(start);
        if(it!=regions.end()&&it->first<start+size)return false;
        if(it!=regions.begin()&&std::prev(it)->second>start)return false;
        regions.emplace(start,start+size);return true;
    };
    if(!region(a,0x38)||!region(tracks->first,tracks->second*24))return {};
    out.tracks.reserve(tracks->second);
    for(std::size_t i=0;i<tracks->second;++i){
        const auto o=tracks->first+i*24;
        auto name=stringAt(o,true);
        auto records=array(o+8,16,100000-out.eventCount);
        if(!name||!records||!region(records->first,records->second*16))return {};
        AnnotationTrack track;track.name=std::move(*name);
        track.events.reserve(records->second);
        for(std::size_t j=0;j<records->second;++j){
            const auto e=records->first+j*16;
            const double time=real(e);auto text=stringAt(e+8,false);
            if(!std::isfinite(time)||!text)return {};
            if(time<0||time>out.duration)++out.outsideDuration;
            track.events.push_back({time,std::move(*text)});
        }
        out.eventCount+=records->second;
        out.tracks.push_back(std::move(track));
    }
    return out;
}
}
