#include "AnnotationRead.h"
#include <limits>
#include <iostream>
int main(){
    using namespace ale;
    std::vector<unsigned char> b(512,0);
    PackView p;p.fixups=true;p.extent=b.size();
    p.sections.push_back({"__data__",0,512,512,512,512,512,512});
    p.objects={{32,"hkaSplineCompressedAnimation"}};
    p.pointers={{72,128},{136,208}};
    auto put=[&](std::size_t o,auto v){std::memcpy(b.data()+o,&v,4);};
    put(48,5u);put(52,1.f);put(80,2u);put(84,0x80000002u);
    put(144,4u);put(148,0x80000004u);
    put(208,.75f);put(224,.25f);put(240,.25f);put(256,1.25f);
    // Allocate non-overlapping, aligned string storage using actual lengths.
    std::size_t cursor=320;
    auto addText=[&](std::size_t field,const char* text){
        const auto size=std::strlen(text)+1;
        if(cursor>b.size()||size>b.size()-cursor)return false;
        p.pointers.push_back({field,cursor});
        std::memcpy(b.data()+cursor,text,size);
        cursor=(cursor+size+7)&~std::size_t(7);
        return true;
    };
    if(!addText(216,"HitFrame")||!addText(232,"weaponSwing")||
       !addText(248,"BFCO_NextWinStart")||!addText(264,"animmotion 0 0 0"))return 12;
    const auto firstText=p.pointers[2].target;
    const auto fail=[](int code){std::cerr<<"Annotation fixture check failed: "<<code<<'\n';return code;};
    auto r=ReadAnnotations(b,p);
    if(!r||r->tracks.size()!=2||r->eventCount!=4||r->outsideDuration!=1)return fail(1);
    if(r->tracks[0].events[0].name!="HitFrame"||r->tracks[0].events[3].time!=1.25||r->tracks[0].events[3].name!="animmotion 0 0 0")return fail(2);
    auto timeline=r->inRangeTimeline();
    if(timeline.size()!=3||timeline[0].name!="weaponSwing"||timeline[1].name!="BFCO_NextWinStart")return fail(3);
    auto events=CollectAnimationEvents(timeline,r->duration,0,.5,false);
    if(!events||events->size()!=2)return fail(4);
    put(208,std::numeric_limits<float>::quiet_NaN());if(ReadAnnotations(b,p))return fail(5);put(208,.75f);
    p.pointers[1].target=128;if(ReadAnnotations(b,p))return fail(6);p.pointers[1].target=208;
    p.pointers[2].target=512;if(ReadAnnotations(b,p))return fail(7);p.pointers[2].target=firstText;
    p.pointers.push_back({216,firstText});if(ReadAnnotations(b,p))return fail(8);p.pointers.pop_back();
    put(144,100001u);if(ReadAnnotations(b,p))return fail(9);put(144,4u);
    put(216,1u);if(ReadAnnotations(b,p))return fail(10);put(216,0u);
    if(!ReadAnnotations(b,p))return fail(11);
    return 0;
}
