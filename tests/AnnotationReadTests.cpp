#include "AnnotationRead.h"
#include <limits>
int main(){
    using namespace ale;
    std::vector<unsigned char> b(512,0);
    PackView p;p.fixups=true;p.extent=b.size();
    p.sections.push_back({"__data__",0,512,512,512,512,512,512});
    p.objects={{32,"hkaSplineCompressedAnimation"}};
    p.pointers={{72,128},{136,208},{216,320},{232,336},{248,352},{264,368}};
    auto put=[&](std::size_t o,auto v){std::memcpy(b.data()+o,&v,4);};
    put(48,5u);put(52,1.f);put(80,2u);put(84,0x80000002u);
    put(144,4u);put(148,0x80000004u);
    put(208,.75f);put(224,.25f);put(240,.25f);put(256,1.25f);
    std::memcpy(b.data()+320,"HitFrame",9);
    std::memcpy(b.data()+336,"weaponSwing",12);
    std::memcpy(b.data()+352,"BFCO_NextWinStart",18);
    std::memcpy(b.data()+368,"animmotion 0 0 0",17);
    auto r=ReadAnnotations(b,p);
    if(!r||r->tracks.size()!=2||r->eventCount!=4||r->outsideDuration!=1)return 1;
    if(r->tracks[0].events[0].name!="HitFrame"||r->tracks[0].events[3].time!=1.25)return 2;
    auto timeline=r->inRangeTimeline();
    if(timeline.size()!=3||timeline[0].name!="weaponSwing"||timeline[1].name!="BFCO_NextWinStart")return 3;
    auto events=CollectAnimationEvents(timeline,r->duration,0,.5,false);
    if(!events||events->size()!=2)return 4;
    put(208,std::numeric_limits<float>::quiet_NaN());if(ReadAnnotations(b,p))return 5;put(208,.75f);
    p.pointers[1].target=128;if(ReadAnnotations(b,p))return 6;p.pointers[1].target=208;
    p.pointers[2].target=512;if(ReadAnnotations(b,p))return 7;p.pointers[2].target=320;
    p.pointers.push_back({216,320});if(ReadAnnotations(b,p))return 8;p.pointers.pop_back();
    put(144,100001u);if(ReadAnnotations(b,p))return 9;put(144,4u);
    put(216,1u);if(ReadAnnotations(b,p))return 10;put(216,0u);
    if(!ReadAnnotations(b,p))return 11;
    return 0;
}
