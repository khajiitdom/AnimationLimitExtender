#include "ReleaseEvidence.h"
#include <iostream>
int main() {
    using namespace ale;
    for (unsigned mask=0;mask<128;++mask) {
        ReleaseEvidence e{bool(mask&1),bool(mask&2),bool(mask&4),bool(mask&8),bool(mask&16),bool(mask&32),bool(mask&64)};
        if (e.reusable() != (mask==127)) return 1;
    }
    BindingObservation a{1,2,3,4,Residency::resident}, b{1,2,0,0,Residency::absent};
    if (compare(a,b)!=Transition::cleared || compare(b,b)!=Transition::absent ||
        compare(a,a)!=Transition::retained || compare(b,a)!=Transition::loaded) return 2;
    b.wrapper=9;
    if (compare(a,b)!=Transition::changedIdentity || compare(a,{})!=Transition::unknown) return 3;
    b={1,2,3,0,Residency::partial};
    if (compare(a,b)!=Transition::partial) return 4;
    std::cout<<"PASS: all 128 release evidence combinations; observed absence never proves ownership\n";
}
