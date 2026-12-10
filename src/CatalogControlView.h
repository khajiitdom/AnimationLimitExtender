#pragma once
#include "CatalogBinding.h"
namespace ale {
// Non-executable ABI storage, with all virtual slots deliberately zero.
// This is a control preparation object, never an engine object.
template<class Payload>
class CatalogControlView {
public:
    using Lease=BindingLease<Payload>;
    static std::unique_ptr<CatalogControlView> create(Lease lease){
        if(!lease)return {};
        auto v=std::unique_ptr<CatalogControlView>(new CatalogControlView(std::move(lease)));
        if(!v->prepare())return {};
        return v;
    }
    CatalogControlView(const CatalogControlView&)=delete;
    CatalogControlView& operator=(const CatalogControlView&)=delete;
    const Lease& lease()const noexcept{return lease_;}
    bool linksValid()const noexcept{
        const auto& p=lease_.owner->pack;
        auto ptr=[](const auto& bytes,std::size_t off){
            std::uintptr_t value=0;std::memcpy(&value,bytes.data()+off,sizeof(value));return value;
        };
        const auto address=[&](std::size_t off){return reinterpret_cast<std::uintptr_t>(p.bytes.data()+off);};
        return ptr(animation_,0)==0&&ptr(binding_,0)==0&&
            ptr(binding_,0x18)==reinterpret_cast<std::uintptr_t>(animation_.data())&&
            ptr(animation_,0x58)==address(lease_.layout.blockOffsets)&&
            ptr(animation_,0x68)==address(lease_.layout.floatOffsets)&&
            ptr(animation_,0x98)==address(lease_.layout.compressed)&&
            ptr(binding_,0x20)==address(lease_.layout.transforms)&&
            (!p.floatMap?ptr(binding_,0x30)==0:ptr(binding_,0x30)==address(lease_.layout.floats));
    }
    // Explicitly separate structural preparation from playable readiness.
    bool playbackReady()const noexcept{return false;}
private:
    explicit CatalogControlView(Lease lease):lease_(std::move(lease)){}
    bool prepare(){
        const auto& p=lease_.owner->pack;
        const auto& l=lease_.layout;
        auto range=[&](std::size_t off,std::size_t n){return off<=p.bytes.size()&&n<=p.bytes.size()-off;};
        if(!p.linked||!p.tracks||p.tracks>4096||p.floatTracks>4096||
            p.transformMap!=p.tracks||p.floatMap!=p.floatTracks||
            !l.blocks||l.blocks>100000||!l.compressedBytes||
            !range(p.animation,0xb0)||!range(p.binding,0x48))return false;
        auto put=[](auto& bytes,std::size_t off,auto value){std::memcpy(bytes.data()+off,&value,sizeof(value));};
        auto array=[&](auto& dst,std::size_t field,std::size_t src,std::uint32_t count,std::size_t stride){
            if(!count)return true;
            if(!range(src,std::size_t(count)*stride))return false;
            put(dst,field,reinterpret_cast<std::uintptr_t>(p.bytes.data()+src));
            put(dst,field+8,count);put(dst,field+12,count|0x80000000u);
            return true;
        };
        const auto* src=p.bytes.data()+p.animation;
        std::memcpy(animation_.data()+0x10,src+0x10,0x10);
        std::memcpy(animation_.data()+0x38,src+0x38,0x1c);
        if(!array(animation_,0x58,l.blockOffsets,l.blocks,4)||
            !array(animation_,0x68,l.floatOffsets,l.blocks,4)||
            !array(animation_,0x98,l.compressed,l.compressedBytes,1)||
            !array(binding_,0x20,l.transforms,p.transformMap,2)||
            !array(binding_,0x30,l.floats,p.floatMap,2))return false;
        put(binding_,0x18,reinterpret_cast<std::uintptr_t>(animation_.data()));
        binding_[0x40]=p.blend;
        return linksValid();
    }
    Lease lease_;
    alignas(16) std::array<unsigned char,0xb0> animation_{};
    alignas(16) std::array<unsigned char,0x48> binding_{};
};
}
