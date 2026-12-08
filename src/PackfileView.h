#pragma once
#include <cstdint>
#include <vector>
#include <array>
#include <string>
#include <algorithm>
#include <cstring>
#include <limits>
#include <map>
#include <utility>
#include <cmath>
namespace ale {
struct PackSection {
    std::string tag;
    std::uint32_t start=0,local=0,global=0,virt=0,exports=0,imports=0,end=0;
};
struct PackFixup { std::size_t source,target; };
struct PackObject { std::size_t offset; std::string name; };
struct PackView {
    std::vector<PackSection> sections;
    std::size_t locals=0,globals=0,virtuals=0;
    std::vector<std::string> classes;
    std::vector<PackFixup> pointers;
    std::vector<PackObject> objects;
    std::string error;
    std::size_t extent=0;
    bool tables=false,fixups=false;
};
inline std::uint32_t PackU32(const unsigned char* p) {
    return std::uint32_t(p[0]) | (std::uint32_t(p[1])<<8) |
        (std::uint32_t(p[2])<<16) | (std::uint32_t(p[3])<<24);
}
inline constexpr std::size_t PackMax=32u*1024u*1024u;
inline PackView InspectPack(const std::vector<unsigned char>& b,bool full) {
    PackView out;
    auto fail=[&](const char* why){out.error=why;return out;};
    constexpr unsigned char magic[]{0x57,0xe0,0xe0,0x57,0x10,0xc0,0xc0,0x10};
    if(b.size()<64 || !std::equal(std::begin(magic),std::end(magic),b.begin()) ||
        PackU32(b.data()+12)!=8 || b[16]!=8 || b[17]!=1)
        return fail("unsupported header/layout");
    const auto n=PackU32(b.data()+20);
    if(!n || n>32 || b.size()<64+48ull*n) return fail("section header bounds");
    out.extent=64+48ull*n;
    for(std::uint32_t i=0;i<n;++i) {
        const auto* p=b.data()+64+48ull*i;
        PackSection t;
        const auto* end=std::find(p,p+19,0);
        t.tag.assign(reinterpret_cast<const char*>(p),reinterpret_cast<const char*>(end));
        t.start=PackU32(p+20); t.local=PackU32(p+24); t.global=PackU32(p+28);
        t.virt=PackU32(p+32); t.exports=PackU32(p+36); t.imports=PackU32(p+40); t.end=PackU32(p+44);
        if(t.start<64+48ull*n || !(t.local<=t.global && t.global<=t.virt &&
            t.virt<=t.exports && t.exports<=t.imports && t.imports<=t.end) ||
            std::uint64_t(t.start)+t.end>PackMax) return fail("section range/order");
        for(const auto& prev:out.sections)
            if(t.end && prev.end && t.start<std::uint64_t(prev.start)+prev.end &&
                prev.start<std::uint64_t(t.start)+t.end) return fail("overlapping sections");
        out.extent=std::max(out.extent,std::size_t(t.start)+t.end);
        out.sections.push_back(std::move(t));
    }
    const auto root=PackU32(b.data()+24), rootOff=PackU32(b.data()+28);
    const auto cls=PackU32(b.data()+32), clsOff=PackU32(b.data()+36);
    if(root>=n || cls>=n || rootOff>=out.sections[root].local ||
        clsOff>=out.sections[cls].local) return fail("root bounds");
    out.tables=true;
    if(!full) return out;
    if(b.size()<out.extent) return fail("truncated section data");
    auto valid=[&](std::uint32_t sec,std::uint32_t off,std::uint32_t bytes){
        return sec<n && std::uint64_t(off)+bytes<=out.sections[sec].local;
    };
    for(std::uint32_t i=0;i<n;++i) {
        const auto& t=out.sections[i];
        for(unsigned kind=0;kind<3;++kind) {
            const std::uint32_t start=kind==0?t.local:kind==1?t.global:t.virt;
            const std::uint32_t stop=kind==0?t.global:kind==1?t.virt:t.exports;
            const std::uint32_t stride=kind==0?8:12;
            auto pos=start;
            for(;stop-pos>=stride;pos+=stride) {
                const auto* p=b.data()+t.start+pos;
                const auto from=PackU32(p);
                if(from==0xffffffffu) {
                    if(!std::all_of(p,b.data()+t.start+stop,[](unsigned char c){return c==0xff;}))
                        return fail("non-padding after sentinel");
                    pos=stop; break;
                }
                const auto targetSection=kind==0?i:PackU32(p+4);
                const auto to=PackU32(p+(kind==0?4:8));
                if(!valid(i,from,8) || !valid(targetSection,to,1)) return fail("fixup target/source bounds");
                if(kind<2) out.pointers.push_back({std::size_t(t.start)+from,
                    std::size_t(out.sections[targetSection].start)+to});
                if(kind==0) ++out.locals;
                else if(kind==1) ++out.globals;
                else {
                    ++out.virtuals;
                    const auto& c=out.sections[targetSection];
                    const auto* str=b.data()+c.start+to;
                    const auto* limit=b.data()+c.start+c.local;
                    const auto* z=std::find(str,limit,0);
                    if(z==limit || z==str || z-str>256) return fail("virtual class string");
                    std::string name(reinterpret_cast<const char*>(str),reinterpret_cast<const char*>(z));
                    out.objects.push_back({std::size_t(t.start)+from,name});
                    if(std::find(out.classes.begin(),out.classes.end(),name)==out.classes.end() && out.classes.size()<64)
                        out.classes.push_back(std::move(name));
                }
            }
            if(!std::all_of(b.data()+t.start+pos,b.data()+t.start+stop,[](unsigned char c){return c==0xff;}))
                return fail("fixup tail padding");
        }
    }
    out.fixups=true; return out;
}

struct PackRelocated {
    std::vector<unsigned char> bytes;
    std::map<std::size_t,std::size_t> edges;
    std::string error;
    std::vector<std::string> finishOverlaps;
    bool relocated=false, linked=false;
    std::size_t binding=0,animation=0;
    std::uint32_t type=0,tracks=0,floatTracks=0,transformMap=0,floatMap=0;
    float duration=0;
    unsigned char blend=0;
    PackRelocated()=default;
    PackRelocated(const PackRelocated&)=delete;
    PackRelocated& operator=(const PackRelocated&)=delete;
    PackRelocated(PackRelocated&&)=default;
    PackRelocated& operator=(PackRelocated&&)=default;
};
// Private, non-executable data only. Never cast these bytes to Havok
// objects, never set vtables, never call virtual methods or destructors.
inline PackRelocated RelocatePack(const std::vector<unsigned char>& original,const PackView& p) {
    PackRelocated out;
    auto fail=[&](const char* why){out.error=why;return std::move(out);};
    if(!p.fixups || original.size()!=p.extent || sizeof(std::uintptr_t)!=8)
        return fail("unverified packfile");
    for(const auto& s:p.sections)
        if(s.exports!=s.imports || s.imports!=s.end) return fail("external symbols unsupported");
    const auto valid=[&](std::size_t offset,std::size_t size){
        for(const auto& s:p.sections)
            if(offset>=s.start && offset<=std::size_t(s.start)+s.local &&
                size<=std::size_t(s.start)+s.local-offset) return true;
        return false;
    };
    for(const auto& e:p.pointers) {
        if(!valid(e.source,8)||!valid(e.target,1)||e.source%8)
            return fail("pointer source alignment/range");
        auto [it,inserted]=out.edges.emplace(e.source,e.target);
        if(!inserted) return fail("duplicate pointer source");
        if(it!=out.edges.begin() && std::prev(it)->first+8>e.source)
            return fail("overlapping pointers");
        auto next=std::next(it);
        if(next!=out.edges.end() && e.source+8>next->first)
            return fail("overlapping pointers");
        if(!std::all_of(original.data()+e.source,original.data()+e.source+8,
            [](unsigned char c){return c==0;})) return fail("nonzero serialized pointer");
    }
    for(const auto& obj:p.objects) {
        if(!valid(obj.offset,8)) return fail("object range");
        // Finish records are not necessarily vtable records. Root container
        // and animation container may be non-polymorphic serialized structs.
        // Only enforce vptr exclusion on the known polymorphic objects that
        // this probe interprets. Unknown classes remain opaque bytes.
        const bool knownVptr=obj.name=="hkaAnimationBinding" ||
            obj.name=="hkaSplineCompressedAnimation" ||
            obj.name=="hkaDefaultAnimatedReferenceFrame";
        const auto edge=out.edges.find(obj.offset);
        if(edge!=out.edges.end()) {
            out.finishOverlaps.push_back(obj.name+" offset="+std::to_string(obj.offset)+
                " target="+std::to_string(edge->second));
            if(knownVptr) {
                out.error="known polymorphic vptr/pointer overlap: "+obj.name;
                return std::move(out);
            }
        }
    }
    out.bytes=original;
    for(const auto& [from,to]:out.edges) {
        const auto ptr=reinterpret_cast<std::uintptr_t>(out.bytes.data()+to);
        std::memcpy(out.bytes.data()+from,&ptr,8);
    }
    for(const auto& [from,to]:out.edges) {
        std::uintptr_t ptr=0;
        std::memcpy(&ptr,out.bytes.data()+from,8);
        if(ptr!=reinterpret_cast<std::uintptr_t>(out.bytes.data()+to))
            return fail("relocated pointer mismatch");
    }
    out.relocated=true;
    // Exactly one binding and one spline animation; do not generalize
    // to multi-animation containers or other formats.
    std::size_t nb=0,na=0;
    for(const auto& obj:p.objects) {
        if(obj.name=="hkaAnimationBinding") {out.binding=obj.offset;++nb;}
        if(obj.name=="hkaSplineCompressedAnimation") {out.animation=obj.offset;++na;}
    }
    if(nb!=1 || na!=1 || !valid(out.binding,0x48)||!valid(out.animation,0x38))
        return fail("unsupported binding/animation layout");
    const auto edge=out.edges.find(out.binding+0x18);
    if(edge==out.edges.end() || edge->second!=out.animation)
        return fail("binding animation link mismatch");
    const auto* a=out.bytes.data()+out.animation;
    const auto* b=out.bytes.data()+out.binding;
    out.type=PackU32(a+0x10);
    std::memcpy(&out.duration,a+0x14,4);
    out.tracks=PackU32(a+0x18);out.floatTracks=PackU32(a+0x1c);
    out.transformMap=PackU32(b+0x28);out.floatMap=PackU32(b+0x38);out.blend=b[0x40];
    if(!std::isfinite(out.duration)||out.duration<=0||out.tracks>65535||
        out.floatTracks>65535||out.transformMap>65535||out.floatMap>65535||out.blend>1)
        return fail("invalid scalar metadata");
    const auto mapValid=[&](std::size_t from,std::uint32_t n){
        if(!n)return true;
        auto it=out.edges.find(from);
        return it!=out.edges.end()&&valid(it->second,std::size_t(n)*2);
    };
    if(!mapValid(out.binding+0x20,out.transformMap)||!mapValid(out.binding+0x30,out.floatMap))
        return fail("track map range");
    out.linked=true;
    return out;
}
}
