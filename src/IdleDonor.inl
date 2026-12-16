// Included once by plugin.cpp in its anonymous namespace. The SKSE task owns
// the loader request. Worker hooks only access published, stable identities.
namespace idleTrial {
using namespace ale::donor;
using Key=ale::ClipSidecar::Identity;
using Graph=RE::BSTSmartPointer<RE::BShkbAnimationGraph>;
struct Trial : Session {
    Graph graph;
    QueueProbeStorage request{};
    QueueContextStorage context{};
    Key learned{}, live{};
    std::uint16_t selected=0xffff;
    Address array=0, loader=0, queue=0, unload=0, targetWrapper=0;
    ale::BindingObservation donor{};
    std::uint32_t count=0;
    ProbeClock::time_point deadline{};
    std::atomic<bool> cancelled{false};
};
// One process-lifetime storage location for a pending/ambiguous request.
// Never call a Havok destructor during DLL shutdown. Drop the graph pin on
// verified release or before a request was started.
Trial& trial() { static auto* const t=new Trial; return *t; }
void note(const char* reason) noexcept {
    try { Log(std::string("ALE donor: ")+reason); } catch(...) {}
}
bool sameGraph(const Key& a,const Key& b) noexcept {
    return a.character==b.character && a.behavior==b.behavior && a.set==b.set;
}
bool sameAsset(const ale::BindingObservation& a,const ale::BindingObservation& b) noexcept {
    return a.state==ale::Residency::resident && a.set==b.set && a.wrapper==b.wrapper &&
           a.binding==b.binding && a.animation==b.animation && a.binding && a.animation;
}
bool arrayInfo(const Key& key,Address& array,std::uint32_t& count) noexcept {
    return ReadValue(key.set+0x10,array) && array && ReadValue(key.set+0x18,count) &&
           count>0 && count<=65534;
}
bool isIdle(RE::hkbClipGenerator* c,const RE::hkbContext& ctx,Key& key,std::uint16_t& index) {
    auto& t=trial();
    if (!c || ctx.character!=t.context.character || c->flags!=0 ||
        static_cast<unsigned>(c->mode.underlying())!=1 || c->mapperData ||
        !c->name.c_str() || _stricmp(c->name.c_str(),"MT_Idle.HKX")!=0 ||
        !c->animationName.c_str()) return false;
    const auto path=NormalizeProducerPath(c->animationName.c_str());
    if (path!=R"(animations\male\mt_idle.hkx)" && path!=R"(animations\female\mt_idle.hkx)")return false;
    return CaptureClipIdentity(c,ctx,1,key,index);
}
bool ordinary(const ale::BindingObservation& o) noexcept {
    std::uint8_t blend=1;
    std::uint32_t tracks=0;
    return o.state==ale::Residency::resident && ReadValue(o.binding+0x40,blend) && blend==0 &&
        ReadValue(o.animation+0x18,tracks) && tracks>0 && tracks<=4096;
}
bool controlOf(RE::hkbClipGenerator* clip,Address& binding,Address& animation) noexcept {
    Address control=0;
    return ReadValue(reinterpret_cast<Address>(clip)+0x88,control) && control &&
        ReadValue(control+0x38,binding) && binding && ReadValue(binding+0x18,animation) && animation;
}
void learn(RE::hkbClipGenerator* c,const RE::hkbContext& ctx,Key k,std::uint16_t source) {
    auto& t=trial();
    Key after{}; std::uint16_t selected=0xffff;
    const int pre=originalNameCount.load(),post=registeredNameCount.load();
    if(pre<=0 || post<=pre || !CaptureClipIdentity(c,ctx,1,after,selected) || after!=k ||
       !validPair(source,selected,pre,post)) return;
    auto* api=IdlePilotOarAPI();
    if(!api)return;
    auto info=api->GetCurrentReplacementAnimationInfo(c);
    const auto path=NormalizeProducerPath(PilotString(info.animationPath.c_str()));
    if(!(path.starts_with(R"(animations\openanimationreplacer\)") ||
         path.starts_with(R"(animations\dynamicanimationreplacer\)")) ||
       !PilotFile(path,"mt_idle.hkx"))return;
    ale::BindingObservation target{};
    LoaderBindingSnapshot(k.character,selected,&target);
    Address binding=0,animation=0,array=0;
    std::uint32_t count=0;
    if(!ordinary(target)||target.set!=k.set||!controlOf(c,binding,animation)||
       target.binding!=binding||target.animation!=animation||!arrayInfo(k,array,count)||
       selected>=count || !t.advance(Phase::learning,Phase::capturing))return;
    t.learned=k; t.selected=selected; t.request.index=source;
    t.array=array; t.count=count; t.targetWrapper=target.wrapper;
    if(t.advance(Phase::capturing,Phase::requested))
        Log("ALE donor: baseline original="+std::to_string(source)+" OAR="+std::to_string(selected)+
            " path="+path+"; original activation untouched");
}
// Called only on an SKSE main-thread task under the current player graph lock.
bool checkSlots(Trial& t) {
    const auto addr=t.learned.character;
    Address set=0,array=0,raw=0;
    std::uint32_t count=0;
    if(!ReadValue(addr+0x68,set)||set!=t.learned.set||!arrayInfo(t.learned,array,count)||
       t.array!=array||t.count!=count||t.selected>=count||t.request.index>=count||
       !ReadValue(array+8ULL*t.selected,raw)||raw!=t.targetWrapper)return false;
    const auto* setup=t.context.character->setup.get();
    const auto* data=setup?setup->data.get():nullptr;
    const auto* strings=data?data->stringData.get():nullptr;
    const auto base=reinterpret_cast<Address>(strings);
    std::string name;
    return strings && ReadValue(base+0x30,array) && array && ReadValue(base+0x38,count) &&
        count>t.selected && count<=65534 && ReadValue(array+8ULL*t.request.index,raw) &&
        raw && ReadSmallString(raw&~Address{1},name) &&
        NormalizeProducerPath(name)==R"(animations\female\mt_idle.hkx)";
}
bool loaderEntries(Trial& t,bool first) {
    const REL::Relocation<Address> singleton{REL::ID(407512)};
    const REL::Relocation<Address> expected{RE::VTABLE_AnimationFileManagerSingleton[0]};
    Address loader=0,table=0,queue=0,unload=0;
    const auto injector=::GetModuleHandleW(L"AnimationInjector.dll");
    if(!injector||!ReadValue(singleton.address(),loader)||!loader||!ReadValue(loader,table)||
       table!=expected.address()||!ReadValue(table+8,queue)||!ReadValue(table+24,unload)||
       !ExecutableInModule(queue,injector)||!ExecutableInModule(unload,injector))return false;
    if(first){t.loader=loader;t.queue=queue;t.unload=unload;}
    return t.loader==loader && t.queue==queue && t.unload==unload;
}
void stop(Trial& t,bool retain,const char* why) {
    t.state=retain?Phase::retained:Phase::finished;
    if(!retain)t.graph.reset();
    note(why);
}
void service(Trial& t,Phase phase) {
    auto* player=RE::PlayerCharacter::GetSingleton();
    RE::BSTSmartPointer<RE::BSAnimationGraphManager> manager;
    if(!player || !player->GetAnimationGraphManager(manager) || !manager){
        if(phase!=Phase::locating)stop(t,phase!=Phase::requested,"SKIP player graph manager gone");
        return;
    }
    RE::BSSpinLockGuard guard(manager->GetRuntimeData().updateLock);
    for(const auto& g:manager->graphs) {
        if(!g || g->holder!=player || !g->projectName.c_str() ||
           _stricmp(g->projectName.c_str(),"DefaultFemale")!=0)continue;
        if(phase==Phase::locating){
            t.graph=g; t.context.character=&g->characterInstance;
            t.deadline=ProbeClock::now()+std::chrono::minutes(3);
            if(t.advance(phase,Phase::learning))note("player DefaultFemale ready; waiting for normal OAR MT_Idle");
            return;
        }
        if(g.get()!=t.graph.get() || &g->characterInstance!=t.context.character)continue;
        if(!checkSlots(t)||!loaderEntries(t,phase==Phase::requested)) {
            stop(t,phase!=Phase::requested,"SKIP graph, name, slot or loader changed; no forced unload");return;
        }
        const auto& ctx=*reinterpret_cast<const RE::hkbContext*>(&t.context);
        auto* dummy=reinterpret_cast<RE::hkbClipGenerator*>(&t.request);
        auto* loader=reinterpret_cast<RE::AnimationFileManagerSingleton*>(t.loader);
        ale::BindingObservation before{};
        LoaderBindingSnapshot(t.learned.character,t.request.index,&before);
        if(phase==Phase::requested){
            if(before.set!=t.learned.set || !before.wrapper || before.wrapper==t.targetWrapper ||
               (before.state!=ale::Residency::absent && before.state!=ale::Residency::resident) ||
               !VerifyNativeReader() || !t.advance(phase,Phase::loading)){
                stop(t,false,"SKIP no eligible donor wrapper");return;
            }
            const auto result=reinterpret_cast<FileFn>(t.queue)(loader,ctx,dummy,nullptr);
            // Only immediate acquisition has been verified on this user's runtime.
            if(result!=1 || (t.request.userData!=4 && t.request.userData!=12)){
                stop(t,true,"SKIP ambiguous or pending Queue; request quarantined until exit");return;
            }
            LoaderBindingSnapshot(t.learned.character,t.request.index,&t.donor);
            if(t.donor.wrapper!=before.wrapper || t.donor.set!=before.set || !ordinary(t.donor)){
                stop(t,true,"SKIP identity changed after Queue; request quarantined until exit");return;
            }
            t.deadline=ProbeClock::now()+std::chrono::minutes(2);
            if(t.advance(Phase::loading,Phase::ready)) note("READY original idle leased; repeat the same walk to idle transition");
            return;
        }
        if(phase==Phase::release && t.advance(phase,Phase::finished)){
            if(!sameAsset(before,t.donor) || (t.request.userData!=4 && t.request.userData!=12)){
                stop(t,true,"RETAIN lease identity changed before release");return;
            }
            const auto result=reinterpret_cast<FileFn>(t.unload)(loader,ctx,dummy,nullptr);
            const bool released=t.request.userData==0;
            stop(t,!released,released?"RELEASED own request; userData=0":"RETAIN unload inconclusive");
            Log("ALE donor: native Unload result="+std::to_string(result));
            return;
        }
    }
    if(phase!=Phase::locating)stop(t,phase!=Phase::requested,"SKIP player graph replaced; no stale loader call");
}
} // namespace idleTrial

void StartDonor() {
    using namespace idleTrial;
    if(!donorGate || !VerifyNativeReader() || !previousActivate.load() ||
        !previousDeactivate.load() || !IdlePilotOarAPI() || !::GetModuleHandleW(L"AnimationInjector.dll")){
        note("SKIP require verified reader, activate/deactivate chain, OAR API and Injector");return;
    }
    auto& t=trial();
    if(t.state!=Phase::inactive)return;
    t.deadline=ProbeClock::now()+std::chrono::minutes(2);
    t.advance(Phase::inactive,Phase::locating);
    note("waiting for player graph; single trial per game process");
}
void CancelDonor() noexcept {
    using namespace idleTrial;
    if(!donorEnabled || !donorGate)return;
    auto& t=trial();
    const auto phase=t.state.load();
    if(phase==Phase::inactive || phase==Phase::finished || phase==Phase::retained)return;
    t.cancelled=true;
    const auto stopped=t.state.exchange(Phase::retained);
    donorGate->disarm();
    if(stopped==Phase::locating || stopped==Phase::learning || stopped==Phase::requested ||
       stopped==Phase::capturing)t.graph.reset();
    note("CANCEL save change; no further publication or unload against old graph; restart for another trial");
}
bool DonorNeedsTick() noexcept {
    using namespace idleTrial;
    if(!donorEnabled)return false;
    const auto phase=trial().state.load();
    return phase==Phase::locating || phase==Phase::learning || phase==Phase::requested ||
           phase==Phase::ready || phase==Phase::release;
}
void TickDonor() noexcept {
    using namespace idleTrial;
    if(!DonorNeedsTick())return;
    auto& t=trial();
    try{
        auto phase=t.state.load();
        if(t.cancelled)return;
        if(phase==Phase::ready || phase==Phase::learning || phase==Phase::locating){
            if(ProbeClock::now()>=t.deadline){
                const bool leased=phase==Phase::ready;
                if(!t.advance(phase,leased?Phase::release:Phase::finished))return;
                note("TIMEOUT no eligible MT_Idle within window");
                if(!leased)t.graph.reset();
                return;
            }
            if(phase!=Phase::locating)return;
        }
        if(phase==Phase::locating || phase==Phase::requested || phase==Phase::release)service(t,phase);
    }catch(...){stop(t,true,"SKIP main task exception; no more loader calls");}
}

namespace idleTrial {
bool prepare(Trial& t,const Key& key,std::uint16_t source) {
    if(!sameGraph(key,t.learned)||source!=t.request.index || !VerifyNativeReader() || t.cancelled)return false;
    ale::BindingObservation donor{},target{};
    LoaderBindingSnapshot(key.character,t.request.index,&donor);
    LoaderBindingSnapshot(key.character,t.selected,&target);
    Address array=0;
    std::uint32_t count=0;
    if(!arrayInfo(key,array,count) || array!=t.array || count!=t.count || !sameAsset(donor,t.donor) ||
        target.set!=key.set || target.wrapper!=t.targetWrapper ||
        (target.state!=ale::Residency::absent && target.state!=ale::Residency::resident) ||
        !t.advance(Phase::ready,Phase::activating))return false;
    t.live=key;
    auto& gate=*donorGate;
    gate.clip=key.clip; gate.set=key.set; gate.slots=array;
    gate.thread=__readgsqword(0x30);
    gate.targetIndex=t.selected; gate.donorIndex=source;
    gate.targetWrapper=t.targetWrapper; gate.donorWrapper=donor.wrapper;
    gate.donorBinding=donor.binding; gate.donorAnim=donor.animation;
    if(!gate.arm(count) || t.cancelled){
        gate.disarm();t.advance(Phase::activating,Phase::release);
        note("SKIP reader not armed");return false;
    }
    return true;
}
void report(Trial& t,RE::hkbClipGenerator* c,const RE::hkbContext& ctx) {
    Key after{}; std::uint16_t index=0xffff;
    Address binding=0,animation=0;
    const bool stable=CaptureClipIdentity(c,ctx,t.live.scope,after,index) && after==t.live && index==t.selected;
    ale::BindingObservation target{},donor{};
    if(stable){
        LoaderBindingSnapshot(after.character,index,&target);
        LoaderBindingSnapshot(after.character,t.request.index,&donor);
    }
    const bool same=stable && sameAsset(donor,t.donor) && target.wrapper==t.targetWrapper &&
        target.set==after.set && ordinary(target) && controlOf(c,binding,animation) &&
        t.observedMatch(binding,target.binding,donor.binding,animation,donor.animation,target.animation);
    const auto* control=c->animationControl.get();
    Log("ALE donor: "+std::string(same?"CONTROL_MATCH":"INCONCLUSIVE")+
        " OAR index="+std::to_string(index)+" donor index="+std::to_string(t.request.index)+
        " controlIsDonor="+std::to_string(binding && binding==t.donor.binding)+
        " distinctFromSlot="+std::to_string(binding && target.binding && binding!=target.binding)+
        " nativeIndexStable="+std::to_string(stable)+" controlPresent="+std::to_string(control!=nullptr)+
        "; activation only, check visible motion; additional slots=0");
}
} // namespace idleTrial

void DonorActivate(ActivateFn original,RE::hkbClipGenerator* c,const RE::hkbContext& ctx) {
    using namespace idleTrial;
    auto& t=trial();
    static thread_local bool nested=false;
    // On same-thread reentry, never let a nested activation consume this trial.
    if(nested) {
        if(donorGate)donorGate->disarm();
        original(c,ctx);return;
    }
    const auto phase=t.state.load();
    if(phase!=Phase::learning && phase!=Phase::ready){
        original(c,ctx);return;
    }
    Key key{};std::uint16_t source=0xffff;
    bool eligible=false,armed=false;
    try{
        eligible=isIdle(c,ctx,key,source);
        if(eligible && phase==Phase::ready)armed=prepare(t,key,source);
    }catch(...){note("SKIP eligibility check failed");}
    if(!armed){
        original(c,ctx);
        if(eligible && phase==Phase::learning)try{learn(c,ctx,key,source);}catch(...){note("SKIP baseline unavailable");}
        return;
    }
    {
        struct Guard {
            Guard(){nested=true;}
            ~Guard(){donorGate->disarm();nested=false;}
        } guard;
        original(c,ctx);
    }
    if(!donorGate->consumed()){
        t.advance(Phase::activating,Phase::release);
        note("FALLBACK reader did not match the learned OAR slot or binding was not ready");
        return;
    }
    try{report(t,c,ctx);}catch(...){note("INCONCLUSIVE result unavailable");}
    t.advance(Phase::activating,Phase::playing);
}
bool BeginDonorEnd(RE::hkbClipGenerator* c,const RE::hkbContext& ctx) noexcept {
    using namespace idleTrial;
    auto& t=trial();
    if(t.state!=Phase::playing || reinterpret_cast<Address>(c)!=t.live.clip ||
       reinterpret_cast<Address>(ctx.character)!=t.live.character ||
       reinterpret_cast<Address>(ctx.behavior)!=t.live.behavior)return false;
    Address binding=0,animation=0,set=0;
    if(!ReadValue(t.live.character+0x68,set)||set!=t.live.set||!controlOf(c,binding,animation)||
       binding!=t.donor.binding||animation!=t.donor.animation) {
        t.advance(Phase::playing,Phase::retained);
        note("RETAIN deactivation identity changed; no forced unload");return false;
    }
    return t.advance(Phase::playing,Phase::deactivating);
}
void FinishDonorEnd() noexcept {
    using namespace idleTrial;
    if(trial().advance(Phase::deactivating,Phase::release))
        note("DEACTIVATED matching donor control; release queued on main thread");
}
