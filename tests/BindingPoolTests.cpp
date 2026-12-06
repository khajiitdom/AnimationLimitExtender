#include "BindingPool.h"
#include <iostream>
struct Fake : ale::BindingPool::Backend {
    int binds=0, unbinds=0;
    bool failBind=false, failUnbind=false;
    bool proven=true;
    ale::ReleaseEvidence releaseEvidence(std::uint16_t, std::uint32_t) noexcept override {
        return {true,true,true,true,true,true,proven};
    }
    bool bind(std::uint16_t, std::uint32_t) noexcept override { ++binds; return !failBind; }
    bool unbind(std::uint16_t, std::uint32_t) noexcept override { ++unbinds; return !failUnbind; }
};
int main() {
    using P=ale::BindingPool;
    Fake b;
    P empty(64876,{},b);
    if (!empty.valid() || empty.acquire(199999) || b.binds) return 1;
    P invalid(64876,{64875},b), duplicate(64876,{64876,64876},b);
    if (invalid.valid() || duplicate.valid()) return 2;
    P p(64876,{64876,64877},b);
    auto a=p.acquire(199999), c=p.acquire(199999), d=p.acquire(65534);
    if (!a || !c || !d || a->token==c->token || a->slot!=c->slot || b.binds!=2 || p.acquire(65535)) return 3;
    if (!p.release(*a) || p.release(*a) || b.unbinds || p.available()) return 4;
    if (!p.release(*c) || b.unbinds!=1 || p.available()!=1) return 5;
    auto e=p.acquire(65535);
    if (!e || e->slot!=a->slot || p.release(*a)) return 6;
    if (!p.release(*e) || !p.release(*d) || !p.drained()) return 7;
    for (std::uint32_t i=65534;i<200000;++i) {
        auto l=p.acquire(i); if (!l || !p.release(*l)) return 8;
    }
    b.failBind=true;
    if (p.acquire(199999) || p.quarantined()!=1 || p.available()!=1) return 9;
    b.failBind=false;
    auto l=p.acquire(199999);
    b.failUnbind=true;
    if (!l || p.release(*l) || p.quarantined()!=2 || p.available() || p.drained()) return 10;
    if (p.acquire(199998) || p.acquire(200000) || p.acquire(10)) return 11;
    Fake unknown;
    unknown.proven=false;
    P uncertain(64876,{64876},unknown);
    auto u=uncertain.acquire(199999);
    if (!u || uncertain.release(*u) || uncertain.available() || uncertain.quarantined()!=1) return 12;
    std::cout<<"PASS: explicit reservation, unique leases, backend failure quarantine, 134466 extended IDs; fake backend only\n";
}
