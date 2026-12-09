#include "RejectionRegistry.h"
int main(){
    ale::RejectionRegistry a(2),b(2);
    auto x=a.record("one.hkx");
    if(!x||*x!=65536||a.record("one.hkx")!=x||a.size()!=1)return 1;
    auto y=a.record("two.hkx");
    if(!y||*y!=65537||a.record("three.hkx")||a.record("")||a.size()!=2)return 2;
    if(!a.resolve(*x)||*a.resolve(*x)!="one.hkx"||a.resolve(65535)||a.resolve(65538))return 3;
    if(b.resolve(*x)||b.record("other.hkx")!=x||*b.resolve(*x)==*a.resolve(*x))return 4;
    ale::RejectionRegistry empty(0);
    if(empty.record("one.hkx"))return 5;
    return 0;
}
