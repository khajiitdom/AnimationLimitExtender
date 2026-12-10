#include "SplinePoseBinding.h"
#include <iostream>
int main(){
    using namespace ale;
    PackRelocated p;PackView view;
    p.bytes.resize(1024);view.fixups=true;
    view.sections.push_back({"data",0,1024,1024,1024,1024,1024,1024});
    p.linked=true;p.type=5;p.duration=1;p.tracks=2;p.floatTracks=4;
    p.transformMap=2;p.floatMap=4;p.animation=0;p.binding=192;
    auto put=[&](std::size_t o,auto v){std::memcpy(p.bytes.data()+o,&v,sizeof(v));};
    auto link=[&](std::size_t o,std::size_t t){p.edges[o]=t;put(o,reinterpret_cast<std::uintptr_t>(p.bytes.data()+t));};
    put(0x10,5u);put(0x14,1.f);put(0x18,2u);put(0x1c,4u);
    put(0x38,2u);put(0x3c,1u);put(0x40,2u);put(0x44,12u);
    put(0x48,1.f);put(0x4c,1.f);put(0x50,1.f);
    put(0x60,1u);put(0x70,1u);put(0xa0,32u);
    put(192+0x28,2u);put(192+0x38,4u);
    link(192+0x18,0);link(192+0x20,320);link(192+0x30,328);
    link(0x58,336);link(0x68,352);link(0x98,384);link(192+0x10,480);
    const char name[]="NPC Root [Root]";
    std::memcpy(p.bytes.data()+480,name,sizeof(name));
    put(320,std::uint16_t(2));put(322,std::uint16_t(0));
    for(unsigned i=0;i<4;++i)put(328+2*i,std::uint16_t(4+i));
    // Two transforms: static translation X on track 0; identity track 1.
    p.bytes[385]=1;
    for(unsigned i=0;i<4;++i)p.bytes[392+i]=3;
    put(396,5.f);put(352,16u);
    for(unsigned i=0;i<4;++i)put(400+i*4,float(i+1));
    auto fail=[](int n){std::cerr<<"Bound spline test "<<n<<'\n';return n;};
    auto binding=ReadSplinePoseBinding(p,view);auto clip=ReadSplineClip(p,view);
    if(!binding||!clip||binding->skeletonName!=name)return fail(1);
    std::vector<DecodedTransform> refs(3);refs[1].translation={7,8,9};
    std::vector<double> floats(8,-1);
    auto sample=SampleBoundSplinePose(*clip,*binding,.5,refs,floats,name,false);
    if(!sample||sample->transforms[2].translation!=Vec3{5,0,0}||
       sample->transforms[1].translation!=Vec3{7,8,9}||
       sample->floats!=std::vector<double>{-1,-1,-1,-1,1,2,3,4})return fail(2);
    if(SampleBoundSplinePose(*clip,*binding,.5,refs,floats,"other",false))return fail(3);
    auto shorter=floats;shorter.pop_back();
    if(SampleBoundSplinePose(*clip,*binding,.5,refs,shorter,name,false))return fail(4);
    binding->blend=1;if(SampleBoundSplinePose(*clip,*binding,.5,refs,floats,name,false))return fail(5);
    binding->blend=0;binding->floatMap[1]=4;
    if(SampleBoundSplinePose(*clip,*binding,.5,refs,floats,name,false))return fail(6);
    put(330,std::uint16_t(4));if(ReadSplinePoseBinding(p,view))return fail(7);
    put(330,std::uint16_t(5));p.transformMap=0;put(192+0x28,0u);
    p.edges.erase(192+0x20);put(192+0x20,std::uintptr_t(0));
    binding=ReadSplinePoseBinding(p,view);
    if(!binding||!binding->transformMap.empty())return fail(8);
    refs.resize(2);
    if(SampleBoundSplinePose(*clip,*binding,.5,refs,floats,name,false))return fail(9);
    if(!SampleBoundSplinePose(*clip,*binding,.5,refs,floats,name,true))return fail(10);
    return 0;
}
