#include "ExtendedIndex.h"
#include <iostream>
#include <limits>
int main() {
    using T=ale::ExtendedIndexTable;
    T table(T::limit);
    const T::Entry low{1,2,3}, high{4,5,6};
    if (!table.put(0,low) || !table.put(65536,high) ||
        table.lookup(0)!=low || table.lookup(65536)!=high ||
        table.lookup(65535) || table.lookup(T::limit) ||
        table.put(65536,low) || table.put(T::limit,high) ||
        !T::nativeIndex(65533) || T::nativeIndex(65534) ||
        T::nativeIndex(65535) || T::nativeIndex(65536)) return 1;
    if (T::limit!=1065536 || !table.put(T::limit-1,high) || table.lookup(T::limit-1)!=high ||
        table.put(65534,low) || table.put(65535,low) || table.lookup(65534)) return 2;
    // Dense stress test, no 16-bit conversion or aliasing.
    T dense(T::limit);
    for (T::Id i=0;i<T::limit;++i) {
        if(i>=T::nativeCount&&i<ale::AdditionalIds::first)continue;
        if (!dense.put(i,{static_cast<std::uintptr_t>(i)+1,0,0})) return 3;
    }
    for (T::Id i=0;i<T::limit;++i) {
        const auto e=dense.lookup(i);
        if(i>=T::nativeCount&&i<ale::AdditionalIds::first){if(e)return 4;continue;}
        if (!e || e->wrapper!=static_cast<std::uintptr_t>(i)+1) return 4;
    }
    T small(1), empty(0), oversized(T::limit+1);
    const auto maxId=(std::numeric_limits<T::Id>::max)();
    if(!small.put(0,low)||small.lookup(0)!=low||small.lookup(1)||small.put(1,high)||
       empty.lookup(0)||empty.put(0,low)||oversized.lookup(0)||oversized.put(0,low)||
       table.lookup(maxId)||table.put(maxId,high)) return 5;
    std::cout<<"ExtendedIndexTests: 1000000 additional entries plus 65534 native entries verified (shadow only)\n";
}
