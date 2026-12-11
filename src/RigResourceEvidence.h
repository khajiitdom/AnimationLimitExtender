#pragma once
#include "SkeletonRead.h"
#include <string_view>
namespace ale {
// Resolve only character-root HKX paths. The declared rig name is a
// graph resource candidate, not an animation export-rig assertion.
inline std::vector<std::string> RigResourceCandidates(std::string_view rig){
    const std::string root="meshes\\actors\\character\\";
    std::vector<std::string> out;
    auto lower=[](std::string s){
        for(char& c:s){
            if(c=='/')c='\\';
            if(c>='A'&&c<='Z')c=char(c-'A'+'a');
        }
        return s;
    };
    auto add=[&](std::string s){
        s=lower(std::move(s));
        if(std::find(out.begin(),out.end(),s)==out.end())out.push_back(std::move(s));
    };
    if(!rig.empty()&&rig.size()<=256){
        auto s=lower(std::string(rig));
        if(s.starts_with("data\\"))s.erase(0,5);
        bool valid=!s.empty()&&!s.starts_with("\\")&&!s.ends_with("\\")&&s.ends_with(".hkx");
        if(s.starts_with(root))s.erase(0,root.size());
        else if(s.starts_with("meshes\\")||s.starts_with("actors\\"))valid=false;
        for(std::size_t i=0;valid&&i<s.size();){
            auto j=s.find('\\',i);if(j==std::string::npos)j=s.size();
            auto part=std::string_view(s).substr(i,j-i);
            if(part.empty()||part=="."||part==".."||part.back()=='.'||part.back()==' ')valid=false;
            for(unsigned char c:part)
                if(c<32||c>=127||c==':'||c=='*'||c=='?'||c=='"'||c=='<'||c=='>'||c=='|')valid=false;
            i=j+1;
        }
        if(valid&&!s.empty())add(root+s);
    }
    add(root+"character assets\\skeleton.hkx");
    add(root+"character assets female\\skeleton_female.hkx");
    return out;
}
struct SkeletonResourceResult {
    std::optional<SkeletonData> skeleton;
    std::string reason;
    std::size_t extent=0,objects=0;
};
// Prefix reader reopens the resource at offset zero for each read.
// No assumption about a sequence of partial stream reads.
template<class ReadPrefix>
SkeletonResourceResult ReadSkeletonResource(ReadPrefix readPrefix){
    SkeletonResourceResult out;
    std::vector<unsigned char> bytes(64);
    if(!readPrefix(bytes)){out.reason="header-open-or-read";return out;}
    const auto count=PackU32(bytes.data()+20);
    constexpr unsigned char magic[]={0x57,0xe0,0xe0,0x57,0x10,0xc0,0xc0,0x10};
    if(!std::equal(std::begin(magic),std::end(magic),bytes.begin())){
        out.reason="unsupported-magic";return out;
    }
    if(!count||count>32){out.reason="section-count";return out;}
    bytes.resize(64+48ULL*count);
    if(!readPrefix(bytes)){out.reason="section-prefix-read";return out;}
    const auto layout=InspectPack(bytes,false);
    out.extent=layout.extent;
    if(!layout.tables){out.reason="layout:"+layout.error;return out;}
    if(layout.extent>4*1024*1024){out.reason="diagnostic-size-budget";return out;}
    bytes.resize(layout.extent);
    if(!readPrefix(bytes)){out.reason="full-extent-read";return out;}
    const auto parsed=InspectPack(bytes,true);
    if(!parsed.fixups){out.reason="fixups:"+parsed.error;return out;}
    out.objects=std::count_if(parsed.objects.begin(),parsed.objects.end(),
        [](const auto& obj){return obj.name=="hkaSkeleton";});
    out.skeleton=ReadSkeleton(bytes,parsed,&out.reason);
    return out;
}
}
