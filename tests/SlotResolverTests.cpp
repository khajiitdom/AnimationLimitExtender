#include "SlotResolver.h"
#include <iostream>
#include <vector>
int main() {
    using R = ale::SlotResolver;
    R r(64900);
    if (!r.valid() || r.available() != 634 || r.lookup(64899) != 64899) return 1;
    std::vector<R::Lease> held;
    for (R::Id i = 64900; i < 65534; ++i) {
        auto lease = r.acquire(i);
        if (!lease || lease->slot != i) return 2;
        held.push_back(*lease);
    }
    if (r.acquire(65534) || r.available() != 0) return 3;
    auto duplicate = r.acquire(64900);
    if (!duplicate || !r.release(held[0]) || r.available() != 0) return 4;
    if (!r.release(*duplicate) || r.available() != 1 || r.lookup(64900)) return 5;
    auto high = r.acquire(199999);
    if (!high || high->slot != 64900 || r.release(held[0])) return 6;
    if (r.acquire(200000) || !r.release(*high)) return 7;
    for (std::size_t i = 1; i < held.size(); ++i) if (!r.release(held[i])) return 8;
    for (R::Id i = 64900; i < 200000; ++i) {
        auto lease = r.acquire(i);
        if (!lease || lease->slot < 64900 || lease->slot >= 65534 || !r.release(*lease)) return 9;
    }
    if (r.available() != 634 || r.lookup(64899) != 64899) return 10;
    R full(65534), invalid(65535), separate(1, 2);
    if (!full.valid() || full.acquire(65534) || invalid.valid() || !separate.acquire(199999)) return 11;
    std::cout << "PASS: 135100 extended virtual IDs cycled through 634 logical native slots; no Skyrim playback tested\n";
    return 0;
}
