#include "IndependentRegistry.h"
int main(){
    ale::IndependentRegistry<int> r(1,1000000);
    auto a=std::make_shared<int>(42),b=std::make_shared<int>(73);
    if(r.insert(1,65535,a)||r.insert(1,1000000,a)||r.insert(2,65536,a))return 1;
    if(!r.insert(1,65536,a)||!r.insert(1,999999,b)||r.insert(1,65536,b))return 2;
    auto held=r.acquire(1,65536);
    if(!held||*held!=42||r.acquire(2,65536)||*r.acquire(1,999999)!=73)return 3;
    if(!r.erase(1,65536)||r.acquire(1,65536)||*held!=42)return 4;
    r.retire();
    if(r.size()||r.acquire(1,999999)||r.insert(1,65536,a)||*held!=42)return 5;
    return 0;
}
