#include "AdditionalIds.h"
#include "IndependentRegistry.h"
#include <charconv>
#include <chrono>
#include <iostream>
#include <limits>
#include <string_view>

int main(int argc,char** argv){
    using A=ale::AdditionalIds;
    using Clock=std::chrono::steady_clock;
    auto fail=[](int n){std::cerr<<"Registry stress check "<<n<<'\n';return n;};
    static_assert(A::capacityForCount(0)==0);
    static_assert(A::capacityForCount(1000001)==1000001);
    static_assert(A::capacityForCount(A::maxCapacity)==A::maxCapacity);
    static_assert(!A::capacityForCount(std::uint64_t(A::maxCapacity)+1));
    static_assert(!A::capacityForCount(std::numeric_limits<std::uint64_t>::max()));
    // Sparse boundary checks deliberately do not allocate the full namespace.
    for(auto count:{200000u,1000000u,5000000u,10000000u,A::maxCapacity}){
        auto cap=A::capacityForCount(count);
        if(!cap)return fail(1);
        auto last=A::fromOrdinal(count-1,*cap);
        if(!last||A::ordinal(*last,*cap)!=count-1||
           A::fromOrdinal(count,*cap)||A::ordinal(A::first+*cap,*cap))return fail(2);
        ale::IndependentRegistry<unsigned> sparse(1,A::first+*cap);
        auto payload=std::make_shared<unsigned>(17);
        if(!sparse.insert(1,A::first,payload)||!sparse.insert(1,*last,payload)||
           sparse.size()!=2||sparse.acquire(1,*last)!=payload||
           sparse.insert(1,A::first+*cap,payload))return fail(3);
    }
    // Default dense test crosses one million; optional argument selects a
    // larger practical stress workload. This is a test size, not an ALE cap.
    std::uint32_t count=1000001;
    if(argc==2){
        std::string_view arg=argv[1];
        auto parsed=std::from_chars(arg.data(),arg.data()+arg.size(),count);
        if(parsed.ec!=std::errc{}||parsed.ptr!=arg.data()+arg.size()||
           count<2||count>A::maxCapacity)return fail(4);
    }else if(argc!=1)return fail(4);
    const auto cap=A::capacityForCount(count);
    if(!cap)return fail(5);
    constexpr std::uint64_t generation=12;
    ale::IndependentRegistry<unsigned> dense(generation,A::first+*cap);
    auto payload=std::make_shared<unsigned>(42);
    std::weak_ptr<const unsigned> weak=payload;
    const auto start=Clock::now();
    for(std::uint32_t i=0;i<count;++i){
        auto id=A::fromOrdinal(i,*cap);
        if(!id||!dense.insert(generation,*id,payload))return fail(6);
    }
    const auto inserted=Clock::now();
    if(dense.size()!=count||dense.insert(generation,A::first,payload)||
       dense.insert(generation,A::first+*cap,payload)||
       dense.insert(generation,65535,payload)||
       dense.insert(generation+1,A::first,payload))return fail(7);
    // Reverse lookup validates every populated key and its ordinal.
    for(std::uint32_t i=count;i>0;--i){
        const auto id=A::fromOrdinal(i-1,*cap);
        if(!id||A::ordinal(*id,*cap)!=i-1||
           dense.acquire(generation,*id)!=payload)return fail(8);
    }
    const auto lookedUp=Clock::now();
    auto held=dense.acquire(generation,A::first+count-1);
    for(std::uint32_t i=0;i<count;i+=2){
        const auto id=A::fromOrdinal(i,*cap);
        if(!id||!dense.erase(generation,*id)||dense.acquire(generation,*id))return fail(9);
    }
    if(dense.size()!=count/2||dense.acquire(generation+1,A::first+1))return fail(10);
    payload.reset();dense.retire();
    if(dense.size()!=0||!held||*held!=42||weak.expired()||
       dense.acquire(generation,A::first+1)||dense.insert(generation,A::first,held))return fail(11);
    held.reset();if(!weak.expired())return fail(12);
    auto ms=[](auto a,auto b){return std::chrono::duration_cast<std::chrono::milliseconds>(b-a).count();};
    std::cout<<"PASS dense logical registry entries="<<count
             <<" insert_ms="<<ms(start,inserted)<<" lookup_ms="<<ms(inserted,lookedUp)
             <<" cleanup_ms="<<ms(lookedUp,Clock::now())
             <<"; shared synthetic payload, not HKX assets or native slots\n";
    return 0;
}
