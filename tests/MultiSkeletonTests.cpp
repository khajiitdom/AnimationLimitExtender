#include "SkeletonRead.h"
#include <iostream>
int main(){
    using namespace ale;
    auto fail=[](int n){std::cerr<<"Multi skeleton regression "<<n<<'\n';return n;};
    std::vector<unsigned char> bytes(4096);
    PackView view;view.fixups=true;view.extent=bytes.size();
    view.sections.push_back({"data",0,4096,4096,4096,4096,4096,4096});
    auto put=[&](std::size_t o,auto x){std::memcpy(bytes.data()+o,&x,sizeof(x));};
    auto arr=[&](std::size_t field,std::size_t offset,unsigned n){
        view.pointers.push_back({field,offset});put(field+8,n);put(field+12,n);
    };
    auto str=[&](std::size_t field,std::size_t offset,const char* value){
        view.pointers.push_back({field,offset});std::memcpy(bytes.data()+offset,value,std::strlen(value)+1);
    };
    auto build=[&](std::size_t a,unsigned n,const char* name){
        view.objects.push_back({a,"hkaSkeleton"});
        str(a+16,a+640,name);
        arr(a+24,a+128,n);arr(a+40,a+160,n);arr(a+56,a+256,n);
        for(unsigned i=0;i<n;++i){
            put(a+128+2*i,std::uint16_t(i?0:65535));
            str(a+160+16*i,a+672+32*i,i?"Child":"Root");
            auto p=a+256+48*i;put(p+28,1.f);
            for(unsigned j=0;j<3;++j)put(p+32+4*j,1.f);
        }
    };
    // Ragdoll first, animation second; no ordinal-based role selection.
    build(0,1,"Ragdoll");build(1024,2,"NPC Root [Root]");
    auto collection=ReadSkeletons(bytes,view);
    if(!collection.complete()||collection.objects!=2||collection.entries.size()!=2||
       collection.entries[0].offset!=0||collection.entries[0].skeleton->name!="Ragdoll"||
       collection.entries[1].offset!=1024||
       collection.entries[1].skeleton->boneNames.size()!=2)return fail(1);
    std::string reason;
    if(ReadSkeleton(bytes,view,&reason)||reason!="skeleton-object-count-or-range")return fail(2);
    if(ReadSkeletonAt(bytes,view,2048,&reason))return fail(3);
    std::reverse(view.objects.begin(),view.objects.end());
    auto reordered=ReadSkeletons(bytes,view);
    if(!reordered.complete()||reordered.entries[0].offset!=1024)return fail(4);
    put(1024+128+2,std::uint16_t(1));
    auto partial=ReadSkeletons(bytes,view);
    if(partial.complete()||partial.entries[0].skeleton||
       partial.entries[0].reason!="bone-parent-order"||!partial.entries[1].skeleton)return fail(5);
    put(1024+128+2,std::uint16_t(0));
    view.objects.push_back({0,"hkaSkeleton"});
    auto duplicate=ReadSkeletons(bytes,view);
    if(duplicate.complete()||!duplicate.entries.empty()||
       duplicate.reason!="duplicate-or-overlapping-skeleton-headers")return fail(6);
    view.objects.pop_back();view.objects.push_back({64,"hkaSkeleton"});
    if(ReadSkeletons(bytes,view).complete())return fail(7);
    view.objects.pop_back();
    // Another skeleton header cannot be used as a fixed pose array.
    for(auto& p:view.pointers)if(p.source==56)p.target=1024;
    auto overlap=ReadSkeletonAt(bytes,view,0,&reason);
    if(overlap||reason!="overlapping-skeleton-object")return fail(8);
    view.fixups=false;
    if(ReadSkeletons(bytes,view).complete())return fail(9);
    std::cout<<"PASS multi-skeleton object enumeration, order independence, partial failures and legacy ambiguity rejection\n";
    return 0;
}
