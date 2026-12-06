#include "VirtualRegistry.h"
#include <iostream>
int main() {
    using R = ale::VirtualRegistry;
    R registry(64900);
    if (!registry.valid() || registry.size() != 64900 || registry.nativeSlot(64899) != 64899) return 1;
    for (R::Id i = 64900; i < R::target; ++i) {
        auto id = registry.append();
        if (!id || *id != i || registry.nativeSlot(i)) return 2;
    }
    if (registry.size() != 200000 || registry.append() || registry.nativeSlot(200000)) return 3;
    if (registry.nativeSlot(0) != 0 || registry.nativeSlot(64899) != 64899) return 4;
    R boundary(65534);
    if (boundary.nativeSlot(65533) != 65533 || boundary.append() != 65534 || boundary.nativeSlot(65534)) return 5;
    R tooLarge(200001);
    if (tooLarge.valid() || tooLarge.append()) return 6;
    R separate(1);
    if (separate.size() != 1 || separate.nativeSlot(0) != 0) return 7;
    std::cout << "PASS: 200000 virtual IDs, existing native mappings preserved, overflow rejected; no engine integration\n";
    return 0;
}
