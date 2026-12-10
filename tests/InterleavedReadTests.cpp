#include "InterleavedRead.h"
#include "InterleavedVerify.h"
int main(){
    std::vector<unsigned char> b(512);
    ale::PackView v;v.fixups=true;v.extent=b.size();
    v.sections.push_back({"data",0,512,512,512,512,512,512});
    v.objects.push_back({0,"hkaInterleavedUncompressedAnimation"});
    v.pointers.push_back({0x38,128});
    auto put=[&](std::size_t o,auto x){std::memcpy(b.data()+o,&x,sizeof(x));};
    put(0x10,1u);put(0x14,1.f);put(0x18,1u);put(0x40,2u);
    for(unsigned i=0;i<2;++i){
        put(128+48*i+28,1.f);
        for(unsigned j=0;j<3;++j)put(128+48*i+32+4*j,1.f);
    }
    put(176,4.f);
    auto c=ale::ReadInterleavedPose(b,v);
    if(!c||c->frames!=2)return 1;
    auto p=c->sample(.5);
    if(!p||p->transforms[0].translation[0]!=2)return 2;
    v.pointers[0].target=480;
    if(ale::ReadInterleavedPose(b,v))return 3;
    v.pointers[0].target=128;put(0x40,3u);
    if(!ale::ReadInterleavedPose(b,v)){/* third zero quaternion rejected */}else return 4;
    put(0x40,2u);
    v.pointers.push_back({0x38,128});
    if(ale::ReadInterleavedPose(b,v))return 5;
    v.pointers.pop_back();
    put(0x38,std::uint64_t{1});
    if(ale::ReadInterleavedPose(b,v))return 6;
    put(0x38,std::uint64_t{0});
    if(!ale::ReadInterleavedPose(b,v))return 7;
    if(!ale::VerifyInterleavedFrames(*c))return 8;
    ale::InterleavedPoseClip multi;
    multi.duration=2.7;multi.frames=7;multi.tracks=2;multi.floatTracks=1;
    multi.transforms.resize(14);
    for(std::size_t i=0;i<7;++i){
        multi.transforms[2*i].translation[0]=double(i)*2;
        multi.transforms[2*i+1].rotation={0,0,0,i%2?-1.0:1.0};
        multi.floats.push_back(double(i));
    }
    if(!ale::VerifyInterleavedFrames(multi))return 9;
    multi.transforms[6].rotation={0,0,0,0};
    if(ale::VerifyInterleavedFrames(multi))return 10;
    return 0;
}
