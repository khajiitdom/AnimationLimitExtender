#include "ClipSidecar.h"
int main() {
    using S=ale::ClipSidecar;
    const S::Identity a{1,2,3,4,5};
    S s;
    if (!s.attach(a,{65536,1022})) return 1;
    auto e=s.resolve(a,1022);
    if (!e || e->extended!=65536 || e->observedNative!=1022) return 2;
    if (s.resolve({1,2,3,4,6},1022) || s.resolve({2,2,3,4,5},1022) ||
        s.resolve({1,3,3,4,5},1022) || s.resolve({1,2,4,4,5},1022) ||
        s.resolve({1,2,3,5,5},1022) || s.resolve(a,1023) ||
        s.attach(a,{65537,1022})) return 3;
    s.retire();
    if (s.resolve(a,1022) || s.attach(a,{65536,1022})) return 4;
    S next;
    const S::Identity b{1,2,3,4,6};
    if (!next.attach(b,{999999,1022}) || next.resolve(a,1022) ||
        !next.resolve(b,1022) || next.resolve(b,1023)) return 5;
    S invalid;
    if (invalid.attach({1,2,3,4,0},{65536,1022}) ||
        invalid.attach(a,{65533,1022}) || invalid.attach(a,{65534,1022}) ||
        invalid.attach(a,{65535,1022}) || invalid.attach(a,{1065536,1022}) ||
        invalid.attach(a,{65536,65535})) return 6;
    S last;
    if(!last.attach(a,{1065535,1022})||!last.resolve(a,1022))return 7;
}
