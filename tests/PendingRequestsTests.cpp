#include "PendingRequests.h"
#include <iostream>
int main() {
    using P=ale::PendingRequests;
    P p(1), q(2), invalid(0);
    if (invalid.begin(1) || invalid.drained(1) || p.begin(65534)) return 1;
    auto a=p.begin(64876), b=p.begin(64876), c=q.begin(64876);
    if (!a || !b || !c || p.drained(64876) || !p.drained(64877)) return 2;
    if (q.acknowledge(*a,P::Outcome::completed) || !p.acknowledge(*a,P::Outcome::completed) ||
        p.acknowledge(*a,P::Outcome::completed) || p.drained(64876)) return 3;
    if (!p.acknowledge(*b,P::Outcome::cancelled) || !p.drained(64876)) return 4;
    auto d=p.begin(64876);
    if (!d || p.acknowledge(*b,P::Outcome::completed) || p.drained(64876)) return 5;
    if (p.acknowledge(*d,P::Outcome::uncertain) || p.drained(64876) ||
        p.acknowledge(*d,P::Outcome::completed)) return 6;
    p.retire();
    if (p.begin(64877) || p.drained(64877) || p.outstanding()!=1) return 7;
    if (!q.acknowledge(*c,P::Outcome::completed) || !q.drained(64876)) return 8;
    std::cout<<"PASS: generation isolation, concurrent requests, stale acknowledgments and uncertain cancellation\n";
}
