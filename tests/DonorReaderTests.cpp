#include "DonorReader.h"
#include <iostream>
#include <fstream>
#include <thread>
#include <cstdlib>
#ifdef __linux__
#include <sys/mman.h>
#include <sys/syscall.h>
#include <asm/prctl.h>
#include <unistd.h>
#endif
using namespace ale::donor;
#define CHECK(x) do { if (!(x)) { std::cerr << "failed at line " << __LINE__ << ": " #x "\n"; std::abort(); } } while(false)

#ifdef __linux__
extern "C" Address invokeReader(void*,void*,void*,Address,void*,unsigned char*);
extern "C" void readerReturn();
void exercise(const char* path) {
    const auto expected=build(0);
    Image actual{};
    std::ifstream in(path,std::ios::binary);
    in.read(reinterpret_cast<char*>(actual.data()),actual.size());
    CHECK(in && in.peek()==EOF && actual==expected);
    // Put code and mutable data on separate pages, as an additional write check.
    auto page=static_cast<std::size_t>(sysconf(_SC_PAGESIZE));
    auto* mem=static_cast<unsigned char*>(mmap(nullptr,2*page,PROT_READ|PROT_WRITE,
        MAP_PRIVATE|MAP_ANONYMOUS,-1,0));
    CHECK(mem!=MAP_FAILED);
    auto* entry=mem+page-telemetryOffset;
    const auto code=build(reinterpret_cast<Address>(&readerReturn));
    std::memcpy(entry,code.data(),code.size());
    CHECK(!mprotect(mem,page,PROT_READ|PROT_EXEC));
    auto* data=reinterpret_cast<Gate*>(entry+gateOffset);
    std::array<Address,16> clip{},set{},other{},a{},b{},ba{},bb{},teb{};
    std::array<Address,3> slots{Address(b.data()),Address(a.data()),Address(a.data())};
    auto copy=slots;
    Address old=0;
    CHECK(!syscall(SYS_arch_prctl,ARCH_GET_GS,&old));
    teb[6]=Address(teb.data());
    CHECK(!syscall(SYS_arch_prctl,ARCH_SET_GS,teb.data()));
    clip[14]=1; set[3]=3;
    a[2]=Address(ba.data()); b[2]=Address(bb.data()); ba[3]=123; bb[3]=456;
    *data={0,0,Address(clip.data()),Address(set.data()),Address(slots.data()),teb[6],1,0,
           slots[1],slots[0],b[2],bb[3]};
    auto call=[&](auto& c,auto& s,Address i,auto& table,Address want) {
        unsigned char zero=7;
        CHECK(invokeReader(entry,c.data(),s.data(),i,table.data(),&zero)==want);
        CHECK(zero==(want==0));
    };
    const auto normal=slots[1],donor=slots[0];
    auto fallback=[&]{call(clip,set,1,slots,normal);CHECK(!data->consumed());};
    fallback();
    CHECK(data->arm(3));
    call(other,set,1,slots,normal); call(clip,other,1,slots,normal);
    call(clip,set,2,slots,normal); call(clip,set,1,copy,normal);
    clip[14]=2; fallback(); clip[14]=1;
    ++teb[6]; fallback(); --teb[6];
    set[3]=0; fallback(); set[3]=3;
    slots[1]=0; call(clip,set,1,slots,0); slots[1]=donor; call(clip,set,1,slots,donor); slots[1]=normal;
    slots[0]=0; fallback(); slots[0]=donor;
    b[2]=0; fallback(); b[2]=Address(bb.data());
    ++bb[3]; fallback(); --bb[3];
    a[2]=0; fallback(); a[2]=b[2]; fallback(); a[2]=Address(ba.data());
    ba[3]=0; fallback(); ba[3]=bb[3]; fallback(); ba[3]=123;
    CHECK(!data->consumed());
    call(clip,set,1,slots,donor);
    CHECK(data->consumed() && data->armed==0 && !data->arm(3));
    call(clip,set,1,slots,normal);
    CHECK(data->matches==1 && slots==copy && clip[14]==1);
    CHECK(!syscall(SYS_arch_prctl,ARCH_SET_GS,old));
    CHECK(!munmap(mem,2*page));
    std::cout<<"Exact donor reader: input guards, changed slots, native fallback, flags and single use passed\n";
}
#endif
int main(int argc,char** argv) {
    CHECK(validPair(1022,60769,56886,64867));
    CHECK(validPair(0,65533,1,65534));
    CHECK(!validPair(1022,1022,56886,64867));
    CHECK(!validPair(1,65534,2,65534) && !validPair(1,65535,2,65536));
    Gate gate{};
    CHECK(!gate.arm(2));
    gate={0,0,1,2,3,4,1,0,5,6,7,8};
    CHECK(!gate.arm(1) && !gate.arm(65535) && gate.arm(2) && !gate.arm(2));
    gate.disarm(); CHECK(!gate.armed);
    Session session;
    CHECK(session.observedMatch(1,2,1,3,3,4));
    CHECK(!session.observedMatch(2,2,1,3,3,4));
    CHECK(!session.observedMatch(1,2,1,3,3,3));
    CHECK(!session.observedMatch(1,0,1,3,3,4));
    session.state=Phase::ready;
    std::atomic<unsigned> won{0};
    std::array<std::thread,8> threads;
    for(auto& t:threads)t=std::thread([&]{if(session.advance(Phase::ready,Phase::activating))++won;});
    for(auto& t:threads)t.join();
    CHECK(won==1 && !session.advance(Phase::ready,Phase::release));
    CHECK(session.advance(Phase::activating,Phase::playing));
    CHECK(session.advance(Phase::playing,Phase::deactivating));
    CHECK(session.advance(Phase::deactivating,Phase::release));
    CHECK(session.advance(Phase::release,Phase::finished));
    CHECK(!session.advance(Phase::release,Phase::finished));
    std::cout<<"Donor session and OAR boundaries passed\n";
#ifdef __linux__
    if(argc==2)exercise(argv[1]);
#else
    (void)argc; (void)argv;
#endif
}
