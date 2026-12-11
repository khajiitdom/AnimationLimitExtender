#include "SkeletonRetryController.h"
#include <iostream>
#include <memory>
#include <chrono>
struct Payload {unsigned id=65536;};
int main(){
    using namespace ale;
    using Clock=std::chrono::steady_clock;
    using namespace std::chrono_literals;
    using D=SkeletonRetryDisposition;
    auto fail=[](int n){std::cerr<<"Runtime lifecycle simulation failed "<<n<<'\n';return n;};
    const Clock::time_point zero{};
    SkeletonRetryController<Payload> retry;
    // v0.10.43/44 regression: eight failed attempts before a second load.
    auto asset=std::make_shared<Payload>();
    std::weak_ptr<const Payload> lease=asset;
    retry.preLoad();retry.acquire(asset);asset.reset();
    if(!retry.resume(zero)||retry.epoch()!=1||lease.expired())return fail(1);
    for(unsigned i=0;i<8;++i){
        auto tick=zero+2s*i;
        auto a=retry.poll(tick);
        if(!a||a->number!=i+1||a->final!=(i==7))return fail(2);
        if(retry.finish(false,a->final)!=(i==7?D::Park:D::Continue))return fail(3);
        if(retry.poll(tick+1s))return fail(4);
    }
    if(retry.active()||lease.expired()||retry.resume(zero+60s)||retry.poll(zero+60s))return fail(5);
    const auto old=retry.epoch();retry.preLoad();
    if(retry.currentTask(old)||!retry.currentTask(old+1)||retry.poll(zero+61s)||lease.expired())return fail(6);
    if(!retry.resume(zero+62s)||retry.resume(zero+62s))return fail(7);
    auto a=retry.poll(zero+62s);
    if(!a||a->number!=1||a->final||retry.finish(true,a->final)!=D::Release)return fail(8);
    if(retry.active()||retry.payload()||!lease.expired())return fail(9);
    // v0.10.41/42 regression: interrupted before exhaustion.
    retry.acquire(std::make_shared<Payload>());
    if(!retry.resume(zero+70s))return fail(10);
    a=retry.poll(zero+70s);
    if(!a||retry.finish(false,a->final)!=D::Continue)return fail(11);
    retry.preLoad();
    if(retry.poll(zero+72s)||!retry.payload()||!retry.resume(zero+100s))return fail(12);
    a=retry.poll(zero+100s);
    if(!a||a->number!=1)return fail(13);
    retry.finish(false,a->final);
    // Deadline can expire even when input events are sparse.
    a=retry.poll(zero+131s);
    if(!a||!a->final||a->number!=2||retry.finish(false,a->final)!=D::Park)return fail(14);
    // Adapter's catalog invalidation and exceptional cleanup use clear().
    lease=retry.payload();retry.clear();
    if(!lease.expired()||retry.active()||retry.resume(zero+132s))return fail(15);
    std::cout<<"PASS shared skeleton lifecycle: exhausted reload, interrupted reload, stale generation, throttling, deadline, ownership\n";
    return 0;
}
