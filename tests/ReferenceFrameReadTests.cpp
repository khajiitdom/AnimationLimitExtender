#include "ReferenceFrameRead.h"
#include <limits>
int main(){
    using namespace ale;
    std::vector<unsigned char> b(512,0);
    PackView p;p.fixups=true;p.extent=b.size();
    p.sections.push_back({"__data__",0,512,512,512,512,512,512});
    p.objects={{32,"hkaSplineCompressedAnimation"},{128,"hkaDefaultAnimatedReferenceFrame"}};
    p.pointers={{64,128},{184,256}};
    auto put=[&](std::size_t o,auto v){std::memcpy(b.data()+o,&v,4);};
    put(32+0x14,2.f);put(128+0x30,2.f);put(128+0x40,3u);
    put(128+0x44,0x80000003u);put(128+0x18,1.f);put(128+0x24,1.f);
    const float samples[]{0,0,0,0,2,4,6,1,4,8,12,2};
    std::memcpy(b.data()+256,samples,sizeof(samples));
    auto r=ReadReferenceFrame(b,p);
    if(!r||r->track.samples.size()!=3||r->up[2]!=1||r->forward[1]!=1)return 1;
    auto mid=r->track.sample(0.5);
    if(!mid||mid->translation!=Vec3{1,2,3}||mid->yaw!=0.5)return 2;
    auto end=r->track.sample(2);
    if(!end||end->translation!=Vec3{4,8,12})return 3;
    p.pointers[0].target=32;if(ReadReferenceFrame(b,p))return 4;p.pointers[0].target=128;
    p.pointers.push_back({184,256});if(ReadReferenceFrame(b,p))return 5;p.pointers.pop_back();
    put(128+0x40,1000001u);if(ReadReferenceFrame(b,p))return 6;put(128+0x40,3u);
    p.pointers[1].target=496;if(ReadReferenceFrame(b,p))return 7;p.pointers[1].target=256;
    put(256,std::numeric_limits<float>::quiet_NaN());if(ReadReferenceFrame(b,p))return 8;put(256,0.f);
    put(128+0x24,0.f);if(ReadReferenceFrame(b,p))return 9;put(128+0x24,1.f);
    put(128+0x30,3.f);if(ReadReferenceFrame(b,p))return 10;put(128+0x30,2.f);
    if(!ReadReferenceFrame(b,p))return 11;
    return 0;
}
