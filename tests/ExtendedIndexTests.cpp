#include "ExtendedIndex.h"
#include <iostream>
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
    if (!table.put(T::limit-1,high) || table.lookup(T::limit-1)!=high) return 2;
    // Dense stress test, no 16-bit conversion or aliasing.
    T dense(T::limit);
    for (T::Id i=0;i<T::limit;++i)
        if (!dense.put(i,{static_cast<std::uintptr_t>(i)+1,0,0})) return 3;
    for (T::Id i=0;i<T::limit;++i) {
        const auto e=dense.lookup(i);
        if (!e || e->wrapper!=static_cast<std::uintptr_t>(i)+1) return 4;
    }
    std::cout<<"ExtendedIndexTests: 1000000 independent entries verified\n";
}
