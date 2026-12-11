#include "LiveReadinessWindow.h"
#include <iostream>
int main(){
    using Clock=std::chrono::steady_clock;
    using namespace std::chrono_literals;
    using W=ale::LiveReadinessWindow<Clock>;
    using D=W::Decision;
    auto fail=[](int n){std::cerr<<"Readiness scheduling regression "<<n<<'\n';return n;};
    const Clock::time_point zero{};
    W w;
    if(w.admit(zero)!=D::Inactive)return fail(1);
    w.schedule(zero);
    // v0.10.52 timeout preceded the next graph-readiness log.
    // A delayed dispatch is not a failed readiness attempt.
    if(w.admit(zero+120s)!=D::FirstAttempt||
       w.attempts()!=1||w.schedulingDelay()!=120s)return fail(2);
    if(w.admit(zero+209s)!=D::Retry||w.attempts()!=2||
       w.admit(zero+210s)!=D::Timeout||w.attempts()!=2)return fail(3);
    if(w.admit(zero+211s)!=D::Timeout)return fail(4);
    w.schedule(zero+220s);
    if(w.admit(zero+220s)!=D::FirstAttempt||w.schedulingDelay()!=0s)return fail(5);
    for(unsigned i=1;i<360;++i)
        if(w.admit(zero+220s+i*1ms)!=D::Retry)return fail(6);
    if(w.admit(zero+221s)!=D::Timeout||w.attempts()!=360)return fail(7);
    w.cancel();
    if(w.admit(zero+300s)!=D::Inactive||w.attempts()!=0)return fail(8);
    w.schedule(zero+400s);
    if(w.admit(zero+401s)!=D::FirstAttempt||w.schedulingDelay()!=1s)return fail(9);
    w.cancel();w.schedule(zero+500s);
    if(w.admit(zero+650s)!=D::FirstAttempt||
       w.admit(zero+740s)!=D::Timeout)return fail(10);
    std::cout<<"PASS delayed first dispatch, bounded readiness, phase reset and preload cancellation\n";
    return 0;
}
