#include "SkeletonRetryWindow.h"
#include <iostream>
int main(){
    using namespace ale;
    auto fail=[](int n){std::cerr<<"Skeleton retry window "<<n<<'\n';return n;};
    SkeletonRetryWindow window;
    if(!window.begin(0)||window.begin(0))return fail(1);
    if(FinishSkeletonAttempt(false,false)!=SkeletonRetryDisposition::Continue)return fail(2);
    if(FinishSkeletonAttempt(false,true)!=SkeletonRetryDisposition::Park)return fail(3);
    // Budget exhaustion preserves the epoch and prevents duplicate rearming.
    if(window.begin(0)||!window.begin(1)||window.begin(1)||window.begin(0))return fail(4);
    if(FinishSkeletonAttempt(true,false)!=SkeletonRetryDisposition::Release||
       FinishSkeletonAttempt(true,true)!=SkeletonRetryDisposition::Release)return fail(5);
    // Releasing the old payload permits a separately acquired payload.
    window.reset();
    if(!window.begin(1)||window.begin(1)||!window.begin(2))return fail(6);
    return 0;
}
