#pragma once
#include <cstdint>
#include <vector>
#include <array>
#include <string>
#include <algorithm>
#include <cstring>
#include <limits>
namespace ale {
struct PackSection {
    std::string tag;
    std::uint32_t start=0,local=0,global=0,virt=0,exports=0,imports=0,end=0;
};
struct PackView {
    std::vector<PackSection> sections;
    std::size_t locals=0,globals=0,virtuals=0;
    std::vector<std::string> classes;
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
}
