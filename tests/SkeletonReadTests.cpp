#include "SkeletonRead.h"
#include <iostream>
int main(){
    using namespace ale;
    std::vector<unsigned char> b(1024);
    PackView p;p.fixups=true;p.extent=b.size();
    p.sections.push_back({"data",0,1024,1024,1024,1024,1024,1024});
    p.objects={{32,"hkaSkeleton"}};
    auto put=[&](std::size_t o,auto x){std::memcpy(b.data()+o,&x,sizeof(x));};
    auto arr=[&](std::size_t f,std::size_t off,unsigned n){
        p.pointers.push_back({f,off});put(f+8,n);put(f+12,0x80000000u|n);
    };
    auto str=[&](std::size_t f,std::size_t off,const char* s){
        p.pointers.push_back({f,off});std::memcpy(b.data()+off,s,std::strlen(s)+1);
    };
    str(48,640,"Root");arr(56,192,2);arr(72,208,2);
    arr(88,256,2);arr(104,384,1);arr(120,400,1);
    str(208,656,"Root");str(224,672,"Child");str(400,688,"hkVis:Weapon");
    put(192,std::uint16_t(65535));put(194,std::uint16_t(0));put(232,1u);
    for(unsigned i=0;i<2;++i){
        auto o=256+48*i;put(o+28,1.f);
        for(unsigned j=0;j<3;++j)put(o+32+4*j,1.f);
    }
    put(304,7.f);put(384,.5f);
    auto fail=[](int n){std::cerr<<"Skeleton read check "<<n<<'\n';return n;};
    auto s=ReadSkeleton(b,p);
    if(!s||s->name!="Root"||s->boneNames!=std::vector<std::string>{"Root","Child"}||
       s->parents!=std::vector<int>{-1,0}||!s->lockTranslation[1]||
       s->reference[1].translation!=Vec3{7,0,0}||
       s->referenceFloats!=std::vector<double>{.5}||s->floatNames[0]!="hkVis:Weapon")return fail(1);
    std::string reason;
    put(194,std::uint16_t(1));if(ReadSkeleton(b,p,&reason)||reason!="bone-parent-order")return fail(2);put(194,std::uint16_t(0));
    put(232,2u);if(ReadSkeleton(b,p,&reason)||reason!="bone-lock-field")return fail(3);put(232,1u);
    put(332,0.f);if(ReadSkeleton(b,p))return fail(4);put(332,1.f);
    put(128,2u);if(ReadSkeleton(b,p))return fail(5);put(128,1u);
    p.pointers[3].target=208;if(ReadSkeleton(b,p))return fail(6);p.pointers[3].target=256;
    if(!ReadSkeleton(b,p,&reason)||!reason.empty())return fail(7);
    s=ReadSkeleton(b,p);
    if(!s||!ValidateSkeletonSnapshot(*s))return fail(8);
    auto invalid=*s;invalid.parents[1]=1;
    if(ValidateSkeletonSnapshot(invalid))return fail(9);
    invalid=*s;invalid.boneNames.pop_back();
    if(ValidateSkeletonSnapshot(invalid))return fail(10);
    invalid=*s;invalid.reference[0].rotation={0,0,0,0};
    if(ValidateSkeletonSnapshot(invalid))return fail(11);
    invalid=*s;invalid.floatNames[0].clear();
    if(ValidateSkeletonSnapshot(invalid))return fail(12);
    // A source hierarchy may be a non-prefix subset of a larger target.
    auto target=*s;
    target.boneNames={"Root","Extra","Child"};
    target.parents={-1,0,0};
    target.reference.insert(target.reference.begin()+1,target.reference.front());
    target.lockTranslation.insert(target.lockTranslation.begin()+1,false);
    auto map=CompareSkeletonHierarchy(*s,target);
    if(!map||*map!=std::vector<std::uint16_t>{0,2})return fail(13);
    target.parents[2]=1;
    if(CompareSkeletonHierarchy(*s,target))return fail(14);
    target.parents[2]=0;target.boneNames[1]="Child";
    if(CompareSkeletonHierarchy(*s,target))return fail(15);
    target.boneNames[1]="Extra";target.name="Different";
    if(CompareSkeletonHierarchy(*s,target))return fail(16);
    target.name=s->name;target.boneNames[2]="Unknown";
    if(CompareSkeletonHierarchy(*s,target))return fail(17);
    return 0;
}
