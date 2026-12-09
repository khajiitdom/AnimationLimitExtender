#include "AdditionalIds.h"
#include "IndependentRegistry.h"
#include <memory>
int main(){
    using A=ale::AdditionalIds;
    static_assert(A::fromOrdinal(0)==65536);
    static_assert(A::fromOrdinal(199999)==265535);
    static_assert(A::fromOrdinal(999999)==1065535);
    static_assert(!A::fromOrdinal(1000000));
    static_assert(!A::ordinal(65535));
    static_assert(!A::ordinal(A::defaultEnd));
    static_assert(A::fromOrdinal(1999999,2000000)==2065535);
    static_assert(!A::fromOrdinal(A::maxCapacity,A::maxCapacity));
    for(std::uint32_t i=0;i<A::defaultCapacity;++i){
        auto id=A::fromOrdinal(i);
        if(!id||A::ordinal(*id)!=i)return 1;
    }
    ale::IndependentRegistry<int> r(1,A::defaultEnd);
    auto p=std::make_shared<int>(1);
    if(!r.insert(1,A::first,p)||!r.insert(1,A::defaultEnd-1,p)||
       r.insert(1,A::defaultEnd,p)||r.insert(1,65535,p))return 2;
    auto held=r.acquire(1,A::defaultEnd-1);
    r.retire();
    if(!held||*held!=1||r.acquire(1,A::defaultEnd-1))return 3;
    return 0;
}
