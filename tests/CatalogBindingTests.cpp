#include "CatalogBinding.h"
#include "CatalogControlView.h"
#include <cassert>
struct Payload{ale::PackRelocated pack;};
int main(){
    using namespace ale;
    PackRelocated p;
    PackView view;
    view.fixups=true;
    view.sections.push_back(PackSection{"data",0,1024,1024,1024,1024,1024,1024});
    p.bytes.resize(1024);p.linked=true;p.type=3;p.tracks=1;p.transformMap=1;p.duration=1;
    p.animation=0;p.binding=192;
    auto put=[&](std::size_t o,auto v){std::memcpy(p.bytes.data()+o,&v,sizeof(v));};
    auto link=[&](std::size_t o,std::size_t t){p.edges[o]=t;put(o,reinterpret_cast<std::uintptr_t>(p.bytes.data()+t));};
    put(0x10,3u);put(0x14,1.0f);put(0x18,1u);
    put(0x38,2u);put(0x3c,1u);put(0x40,2u);put(0x44,4u);
    put(0x48,1.0f);put(0x4c,1.0f);put(0x50,1.0f);
    put(0x60,1u);put(0x70,1u);put(0xa0,32u);
    put(192+0x28,1u);
    link(192+0x18,0);link(192+0x20,320);link(0x58,336);link(0x68,352);link(0x98,384);
    BindingLayoutIssue issue=BindingLayoutIssue::Metadata;
    auto valid=CheckBindingLayout(p,view,BindingLayoutPolicy::ExplicitOnly,&issue);
    if(issue!=BindingLayoutIssue::None)return 21;
    put(0x50,0.f);
    if(CheckBindingLayout(p,view,BindingLayoutPolicy::ExplicitOnly,&issue)||
       issue!=BindingLayoutIssue::Timing)return 22;
    put(0x50,1.f);
    if(!valid||valid->blocks!=1||valid->transforms!=320)return 1;
    put(336,32u);if(CheckBindingLayout(p,view))return 2;put(336,0u);
    put(0x50,0.0f);if(CheckBindingLayout(p,view))return 3;put(0x50,1.0f);
    put(192+0x20,std::uintptr_t{0});if(CheckBindingLayout(p,view))return 4;link(192+0x20,320);
    view.sections[0].local=400;if(CheckBindingLayout(p,view))return 5;view.sections[0].local=1024;
    link(0x68,336);
    if(CheckBindingLayout(p,view))return 10;
    link(0x68,352);
    link(192+0x20,384);
    if(CheckBindingLayout(p,view))return 11;
    link(192+0x20,320);
    if(!CheckBindingLayout(p,view))return 12;
    // The original HKX corpus uses an omitted transform map.
    p.edges.erase(192+0x20);put(192+0x20,std::uintptr_t{0});
    p.transformMap=0;put(192+0x28,0u);
    if(CheckBindingLayout(p,view))return 17;
    auto implicit=CheckBindingLayout(p,view,BindingLayoutPolicy::OfflineInspection);
    if(!implicit||!implicit->implicitTransformMap)return 18;
    link(192+0x20,320);
    if(CheckBindingLayout(p,view,BindingLayoutPolicy::OfflineInspection))return 19;
    p.transformMap=1;put(192+0x28,1u);
    if(!CheckBindingLayout(p,view))return 20;
    auto owner=std::make_shared<Payload>();owner->pack=std::move(p);
    BindingLease<Payload> lease{owner,*valid};owner.reset();
    if(!lease||lease.owner->pack.bytes.size()!=1024)return 6;
    auto control=CatalogControlView<Payload>::create(lease);
    if(!control||!control->linksValid()||control->playbackReady())return 7;
    lease={};
    if(!control->linksValid()||!control->lease().owner)return 8;
    auto bad=control->lease();
    bad.layout.compressed=bad.owner->pack.bytes.size();
    if(CatalogControlView<Payload>::create(bad))return 9;
    std::weak_ptr<const Payload> lifetime=control->lease().owner;
    bad={};
    auto second=CatalogControlView<Payload>::create(control->lease());
    if(!second||!second->linksValid())return 13;
    control.reset();
    if(!second->linksValid()||second->playbackReady())return 14;
    if(lifetime.expired())return 15;
    second.reset();
    if(!lifetime.expired())return 16;
    return 0;
}
