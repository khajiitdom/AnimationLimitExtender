#pragma once
#include "PackfileView.h"
#include "DecodedPose.h"
namespace ale {
// Skyrim SE hk_2010 x64 skeleton layout, documented in PyNifly:
// https://github.com/BadDogSkyrim/PyNifly/blob/main/docs/hkx_skeleton_format.md
// Serialized data only. No native objects or inference of source bone order.
struct SkeletonData {
    std::string name;
    std::vector<std::string> boneNames,floatNames;
    std::vector<int> parents;
    std::vector<bool> lockTranslation;
    std::vector<DecodedTransform> reference;
    std::vector<double> referenceFloats;
};

// Shared shape/value checks for owned snapshots. Names are deliberately not
// treated as proof of source track order.
inline bool ValidateSkeletonSnapshot(const SkeletonData& s){
    const auto n=s.reference.size();
    if(s.name.empty()||!n||n>4096||s.boneNames.size()!=n||
       s.parents.size()!=n||s.lockTranslation.size()!=n||
       s.referenceFloats.size()>4096||s.floatNames.size()!=s.referenceFloats.size())return false;
    for(std::size_t i=0;i<n;++i){
        if(s.boneNames[i].empty()||s.parents[i]<-1||
           (s.parents[i]>=0&&std::size_t(s.parents[i])>=i))return false;
        const auto& t=s.reference[i];
        for(double v:t.translation)if(!std::isfinite(v))return false;
        for(double v:t.scale)if(!std::isfinite(v))return false;
        if(!NormalizeQuaternion(t.rotation))return false;
    }
    for(std::size_t i=0;i<s.floatNames.size();++i)
        if(s.floatNames[i].empty()||!std::isfinite(s.referenceFloats[i]))return false;
    return true;
}

// Compare two independently obtained skeleton hierarchies by unique bone
// names, not positional prefix or equal counts. A candidate is NOT evidence
// that any unnamed animation was authored against the source skeleton.
inline std::optional<std::vector<std::uint16_t>> CompareSkeletonHierarchy(
    const SkeletonData& source,const SkeletonData& target){
    if(!ValidateSkeletonSnapshot(source)||!ValidateSkeletonSnapshot(target)||
       source.name!=target.name||source.boneNames.size()>target.boneNames.size())return {};
    std::map<std::string,std::uint16_t> indices;
    for(std::size_t i=0;i<target.boneNames.size();++i)
        if(!indices.emplace(target.boneNames[i],static_cast<std::uint16_t>(i)).second)return {};
    std::vector<std::uint16_t> map;
    std::vector<bool> used(target.boneNames.size(),false);
    for(const auto& name:source.boneNames){
        auto it=indices.find(name);
        if(it==indices.end()||used[it->second])return {};
        used[it->second]=true;map.push_back(it->second);
    }
    for(std::size_t i=0;i<map.size();++i){
        const int p=source.parents[i];
        const int expected=p<0?-1:static_cast<int>(map[static_cast<std::size_t>(p)]);
        if(target.parents[map[i]]!=expected)return {};
    }
    return map;
}

// Explicit object selection is for serialized inspection only. No rig role
// is inferred from the ordinal or offset.
inline std::optional<SkeletonData> ReadSkeletonAt(const std::vector<unsigned char>& bytes,
    const PackView& view,std::size_t a,std::string* reason=nullptr){
    auto fail=[&](const char* why)->std::optional<SkeletonData>{
        if(reason)*reason=why;
        return {};
    };
    if(reason)reason->clear();
    if(!view.fixups||view.extent!=bytes.size())return fail("invalid-pack-view");
    auto limit=[&](std::size_t o)->std::optional<std::size_t>{
        for(const auto& s:view.sections){
            auto end=std::uint64_t(s.start)+s.local;
            if(o>=s.start&&o<end&&end<=bytes.size())return std::size_t(end);
        }
        return {};
    };
    auto range=[&](std::size_t o,std::size_t n){
        auto end=limit(o);return end&&n<=*end-o;
    };
    const auto n=std::count_if(view.objects.begin(),view.objects.end(),
        [&](const auto& obj){return obj.name=="hkaSkeleton"&&obj.offset==a;});
    if(n!=1||!range(a,120))return fail("skeleton-object-count-or-range");
    std::map<std::size_t,std::size_t> links;
    for(const auto& e:view.pointers)if(!links.emplace(e.source,e.target).second)return fail("duplicate-fixup");
    auto zero=[&](std::size_t o){
        return range(o,8)&&std::all_of(bytes.begin()+o,bytes.begin()+o+8,
            [](unsigned char x){return x==0;});
    };
    auto stringAt=[&](std::size_t field)->std::optional<std::string>{
        if(!zero(field))return {};
        auto i=links.find(field);if(i==links.end())return {};
        auto end=limit(i->second);if(!end)return {};
        const auto* start=bytes.data()+i->second;
        const auto* stop=bytes.data()+std::min(*end,i->second+4097);
        const auto* z=std::find(start,stop,0);
        if(z==stop||z==start)return {};
        return std::string(reinterpret_cast<const char*>(start),reinterpret_cast<const char*>(z));
    };
    struct Array {std::size_t offset,count;};
    auto array=[&](std::size_t field,std::size_t stride,std::size_t align)->std::optional<Array>{
        if(!range(field,16)||!zero(field))return {};
        auto count=PackU32(bytes.data()+field+8);
        auto capacity=PackU32(bytes.data()+field+12)&0x3fffffffu;
        auto i=links.find(field);
        if(count>4096||capacity<count)return {};
        if(!count)return i==links.end()?std::optional<Array>{Array{0,0}}:std::nullopt;
        if(i==links.end()||i->second%align||!range(i->second,std::size_t(count)*stride))return {};
        return Array{i->second,count};
    };
    auto name=stringAt(a+0x10);
    auto parents=array(a+0x18,2,2),bones=array(a+0x28,16,8);
    auto pose=array(a+0x38,48,16),floats=array(a+0x48,4,4);
    auto slots=array(a+0x58,8,8);
    if(!name)return fail("skeleton-name");
    if(!parents||!bones||!pose||!floats||!slots)return fail("skeleton-array-layout");
    if(!bones->count||parents->count!=bones->count||pose->count!=bones->count||
       floats->count!=slots->count)return fail("skeleton-array-shape");
    struct Region{std::size_t start,size;};
    const Region regions[]={{a,120},{parents->offset,parents->count*2},
        {bones->offset,bones->count*16},{pose->offset,pose->count*48},
        {floats->offset,floats->count*4},{slots->offset,slots->count*8}};
    for(unsigned i=0;i<6;++i)for(unsigned j=i+1;j<6;++j)
        if(regions[i].size&&regions[j].size&&
           regions[i].start<regions[j].start+regions[j].size&&
           regions[j].start<regions[i].start+regions[i].size)return fail("overlapping-skeleton-regions");
    // A selected object's fixed regions must not alias another skeleton's
    // header. Shared array/string storage is not assumed to be exclusive.
    for(const auto& obj:view.objects){
        if(obj.name!="hkaSkeleton"||obj.offset==a)continue;
        if(!range(obj.offset,120))return fail("other-skeleton-object-range");
        for(const auto& region:regions)
            if(region.size&&region.start<obj.offset+120&&
               obj.offset<region.start+region.size)return fail("overlapping-skeleton-object");
    }
    auto real=[&](std::size_t o){float v;std::memcpy(&v,bytes.data()+o,4);return double(v);};
    SkeletonData out;out.name=std::move(*name);
    for(std::size_t i=0;i<bones->count;++i){
        auto bone=stringAt(bones->offset+16*i);
        if(!bone)return fail("bone-name");
        auto lock=PackU32(bytes.data()+bones->offset+16*i+8);
        if(lock>1)return fail("bone-lock-field");
        auto off=parents->offset+2*i;
        unsigned raw=unsigned(bytes[off])|(unsigned(bytes[off+1])<<8);
        int parent=raw==65535?-1:int(raw);
        if(parent!=-1&&std::size_t(parent)>=i)return fail("bone-parent-order");
        DecodedTransform t;off=pose->offset+48*i;
        for(unsigned j=0;j<3;++j){
            t.translation[j]=real(off+j*4);t.scale[j]=real(off+32+j*4);
            if(!std::isfinite(t.translation[j])||!std::isfinite(t.scale[j]))return fail("nonfinite-reference-transform");
        }
        for(unsigned j=0;j<4;++j)t.rotation[j]=real(off+16+j*4);
        auto q=NormalizeQuaternion(t.rotation);if(!q)return fail("reference-rotation");
        t.rotation=*q;
        out.boneNames.push_back(std::move(*bone));out.parents.push_back(parent);
        out.lockTranslation.push_back(lock!=0);out.reference.push_back(t);
    }
    for(std::size_t i=0;i<slots->count;++i){
        auto slot=stringAt(slots->offset+8*i);
        auto value=real(floats->offset+4*i);
        if(!slot||!std::isfinite(value))return fail("float-slot-or-reference");
        out.floatNames.push_back(std::move(*slot));out.referenceFloats.push_back(value);
    }
    return out;
}

// Keep existing single-object consumers fail-closed on ambiguous resources.
inline std::optional<SkeletonData> ReadSkeleton(const std::vector<unsigned char>& bytes,
    const PackView& view,std::string* reason=nullptr){
    if(reason)reason->clear();
    if(!view.fixups||view.extent!=bytes.size()){
        if(reason)*reason="invalid-pack-view";
        return {};
    }
    std::size_t offset=0,count=0;
    for(const auto& obj:view.objects)if(obj.name=="hkaSkeleton"){offset=obj.offset;++count;}
    if(count!=1){
        if(reason)*reason="skeleton-object-count-or-range";
        return {};
    }
    return ReadSkeletonAt(bytes,view,offset,reason);
}
struct SkeletonObjectResult {
    std::size_t offset=0;
    std::optional<SkeletonData> skeleton;
    std::string reason;
};
struct SkeletonCollection {
    std::size_t objects=0;
    std::vector<SkeletonObjectResult> entries;
    std::string reason;
    bool complete()const{
        return reason.empty()&&objects>0&&entries.size()==objects&&
            std::all_of(entries.begin(),entries.end(),[](const auto& e){return e.skeleton.has_value();});
    }
};
// Enumerate all declared skeleton objects, never automatically choose one.
// Bounded diagnostic count, unrelated to animation inventory capacity.
inline SkeletonCollection ReadSkeletons(const std::vector<unsigned char>& bytes,const PackView& view){
    SkeletonCollection out;
    if(!view.fixups||view.extent!=bytes.size()){
        out.reason="invalid-pack-view";return out;
    }
    out.objects=std::count_if(view.objects.begin(),view.objects.end(),
        [](const auto& obj){return obj.name=="hkaSkeleton";});
    if(!out.objects||out.objects>16){
        out.reason="skeleton-object-count-budget";return out;
    }
    std::vector<std::size_t> offsets;
    for(const auto& obj:view.objects)if(obj.name=="hkaSkeleton")offsets.push_back(obj.offset);
    auto ordered=offsets;std::sort(ordered.begin(),ordered.end());
    for(std::size_t i=1;i<ordered.size();++i)
        if(ordered[i]-ordered[i-1]<120){
            out.reason="duplicate-or-overlapping-skeleton-headers";return out;
        }
    for(auto offset:offsets){
        SkeletonObjectResult entry;entry.offset=offset;
        entry.skeleton=ReadSkeletonAt(bytes,view,offset,&entry.reason);
        out.entries.push_back(std::move(entry));
    }
    if(!out.complete())out.reason="incomplete-skeleton-collection";
    return out;
}
}
