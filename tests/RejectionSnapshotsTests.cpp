#include "RejectionSnapshots.h"
int main(){
    using S=ale::RejectionSnapshots;
    S store;
    auto make=[](std::uint64_t g,const char* project,const char* path){
        auto s=std::make_shared<S::Snapshot>(S::Snapshot{g,project,"Actors",ale::RejectionRegistry{}});
        s->entries.record(path);
        return s;
    };
    auto a=make(1,"Female","a.hkx"), b=make(2,"Female","b.hkx"), c=make(1,"Male","c.hkx");
    if(!store.publish(a)||!store.publish(c)||store.acquire("Female","Actors",2))return 1;
    auto lease=store.acquire("Female","Actors",1);
    if(!lease||!store.publish(b)||store.publish(a)||store.acquire("Female","Actors",1))return 2;
    if(!store.acquire("Male","Actors",1)||*lease->entries.resolve(65536)!="a.hkx")return 3;
    store.clear();
    if(store.acquire("Female","Actors",2)||*lease->entries.resolve(65536)!="a.hkx")return 4;
    return 0;
}
