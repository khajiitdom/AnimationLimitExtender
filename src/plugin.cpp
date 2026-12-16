#include <SKSE/SKSE.h>
#include <SKSE/Logger.h>
#include <RE/Skyrim.h>
#include <RE/H/hkbCharacterSetup.h>
#include <RE/H/hkbCharacterData.h>
#include <RE/H/hkbCharacterStringData.h>
#include <RE/H/hkbAnimationBindingSet.h>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <algorithm>
#include <cctype>
#include <mutex>
#include <atomic>
#include <chrono>
#include <RE/B/BSInputDeviceManager.h>
#include <RE/I/InputEvent.h>
#include <cstring>
#include <type_traits>
#include "ReleaseEvidence.h"
#include "VirtualRegistry.h"
#include "ExtendedIndex.h"
#include "ClipSidecar.h"
#include "DonorReader.h"
#include <intrin.h>
#include "PackfileView.h"
#include "SplineValidation.h"
#include "CatalogBinding.h"
#include "CatalogControlView.h"
#include "NamedSkeletonPlayback.h"
#include "ObservedPoseComparison.h"
#include "LiveReadinessWindow.h"
#include "ResidentBindingEvidence.h"
#include "CatalogFrameProbe.h"
#include "RigResourceEvidence.h"
#include "ResourceMappingEvidence.h"
#include "ActiveMappingEvidence.h"
#include "GraphPoseEvidence.h"
#include "SnapshotPoseAdapter.h"
#include "NativeReadinessEvidence.h"
#include "ClipProducerEvidence.h"
#include "PartialTrackProbe.h"
#include "GraphSkeletonCompat.h"
#include "SkeletonRetryController.h"
#include "IndependentRegistry.h"
#include "AdditionalIds.h"
#include "RejectionRegistry.h"
#include "RejectionSnapshots.h"
#include "RegistrationIdentityLedger.h"
#include "CooperativeCandidates.h"
#include "OpenAnimationReplacerAPI-Animations.h"
#include <RE/H/hkaAnimationBinding.h>
#include <RE/B/BSResourceNiBinaryStream.h>
#include <RE/H/hkRefPtr.h>
#include <RE/H/hkReferencedObject.h>
#include <RE/H/hkbClipGenerator.h>
#include <RE/H/hkbContext.h>
#include <RE/A/AnimationFileManagerSingleton.h>
#include <array>
#include <iomanip>
#include <sstream>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>

namespace fs = std::filesystem;
namespace {
    constexpr std::uint32_t kResearchTarget = ale::AdditionalIds::defaultCapacity;
    bool nativeEnabled = false;
    std::ofstream primaryLog;
    std::ofstream secondaryLog;
    std::mutex logMutex;

    void Log(const std::string& message) {
        std::scoped_lock lock(logMutex);
        if (primaryLog.is_open()) primaryLog << message << std::endl;
        if (secondaryLog.is_open()) secondaryLog << message << std::endl;
    }

    void OpenLogs() {
        const auto primary = SKSE::log::log_directory();
        if (primary) primaryLog.open(*primary / "AnimationLimitExtender.log", std::ios::trunc);
        std::error_code ec;
        const auto secondary = fs::absolute("Data/SKSE/Plugins/AnimationLimitExtender.runtime.log", ec);
        if (!ec) secondaryLog.open(secondary, std::ios::trunc);
        Log("AnimationLimitExtender 0.10.96 - experimental coordinated registration");
        Log("Idle pilot logging: Q7_Idle / MT_Idle; activation evidence only; OAR selection queried via public API");
        Log("Research target: " + std::to_string(kResearchTarget) + " ADDITIONAL logical IDs per project (legacy diagnostic budget only; inventory uses candidate count); NOT an active engine limit.");
        Log(std::string("Primary log open: ") + (primaryLog.is_open() ? "yes" : "no"));
        Log(std::string("Secondary log open: ") + (secondaryLog.is_open() ? "yes" : "no"));
        if (primary) Log("Primary path: " + (*primary / "AnimationLimitExtender.log").string());
        if (!ec) Log("Secondary path: " + secondary.string());
    }

    void Scan() {
        std::map<std::string, std::size_t> counts;
        std::error_code ec;
        const fs::path root = "Data/Meshes/Actors";
        std::size_t total = 0;
        for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end; it != end && !ec; it.increment(ec)) {
            std::error_code status;
            if (!it->is_regular_file(status)) continue;
            auto ext = it->path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c){ return static_cast<char>(std::tolower(c)); });
            if (ext != ".hkx") continue;
            auto rel = it->path().lexically_relative(root);
            if (rel.begin() != rel.end()) { ++counts[rel.begin()->string()]; ++total; }
        }
        for (const auto& [group, count] : counts) Log("Loose HKX files: " + group + " = " + std::to_string(count));
        Log("Total loose HKX files: " + std::to_string(total));
        if (ec) Log("Scan incomplete: " + ec.message());
        Log("Inventory only: includes behavior and other HKX files; not binding counts; BSA excluded; no limit changes.");
    }

    template <class A>
    std::string ArrayInfo(const A& array) {
        const auto size = array.size();
        const auto cap = array.capacity();
        if (size < 0 || cap < size || (size > 0 && !array.data()))
            return "invalid array metadata";
        return "size=" + std::to_string(size) + ", capacity=" + std::to_string(cap);
    }

    constexpr std::uint32_t kProbeVirtualId = 100000;
    std::string probeName;
    std::atomic<int> originalNameCount{0}, registeredNameCount{0};
    struct ProducerCatalog {
        std::vector<std::string> names;
        std::map<std::string,std::uint32_t> ids;
        std::size_t nativeCount=0;
        std::vector<fs::path> loosePaths;
        ale::AdditionalIds::Id capacity=0;
    };
    std::mutex producerMutex;
    std::shared_ptr<const ProducerCatalog> producerCatalog;
    struct RejectedAssetRequest {
        ale::RejectionSnapshots::Lease snapshot;
        std::shared_ptr<const ProducerCatalog> inventory;
        std::uint32_t rejectionId=0,inventoryId=0;
    };
    std::mutex rejectedRequestMutex;
    std::optional<RejectedAssetRequest> rejectedRequest;
    std::string NormalizeProducerPath(std::string path){
        for(auto& c:path){if(c=='/')c=static_cast<char>(92);c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));}
        const std::string prefix=R"(data\meshes\actors\character\)";
        const std::string prefix2=R"(meshes\actors\character\)";
        if(path.starts_with(prefix))path.erase(0,prefix.size());
        else if(path.starts_with(prefix2))path.erase(0,prefix2.size());
        return path;
    }
    void PublishProducerCatalog(std::vector<std::string> names){
        auto catalog=std::make_shared<ProducerCatalog>();
        catalog->names=std::move(names);catalog->nativeCount=catalog->names.size();
        if(catalog->nativeCount>65534)return;
        for(std::size_t i=0;i<catalog->nativeCount;++i)
            catalog->ids.try_emplace(NormalizeProducerPath(catalog->names[i]),static_cast<std::uint32_t>(i));
        // Inventory loose replacement assets, not proven overflow rejections.
        const fs::path root="Data/Meshes/Actors/Character";
        std::error_code ec;
        std::vector<std::pair<std::string,fs::path>> unmatched;
        unsigned conversionErrors=0;
        std::size_t scanned=0;
        for(fs::recursive_directory_iterator it(root,fs::directory_options::skip_permission_denied,ec),end;
            it!=end&&!ec;it.increment(ec)){
            std::error_code status;
            if(!it->is_regular_file(status))continue;
            ++scanned;
            std::string path;
            try{
                // UTF-8 conversion instead of the Windows narrow codepage.
                const auto u8=it->path().lexically_relative(root).u8string();
                path=NormalizeProducerPath(std::string(u8.begin(),u8.end()));
            }catch(const std::exception&){++conversionErrors;continue;}
            if(!path.ends_with(".hkx")||(!path.starts_with(R"(animations\openanimationreplacer\)")&&
                !path.starts_with(R"(animations\dynamicanimationreplacer\)")))continue;
            if(!catalog->ids.contains(path))unmatched.emplace_back(std::move(path),it->path());
            // No 200K early cutoff: count unique additional paths after deduplication.
        }
        std::sort(unmatched.begin(),unmatched.end(),[](const auto& a,const auto& b){return a.first<b.first;});
        unmatched.erase(std::unique(unmatched.begin(),unmatched.end(),[](const auto& a,const auto& b){return a.first==b.first;}),unmatched.end());
        Log("HKX live stage 145: "+std::string(!ec&&!conversionErrors?"PASS":"OBSERVED")+
            " scanned="+std::to_string(scanned)+" conversion errors="+std::to_string(conversionErrors)+
            " filesystem error="+std::to_string(ec.value())+"; UTF-8 keys, wide paths retained");
        const auto capacity=ale::AdditionalIds::capacityForCount(unmatched.size());
        if(!capacity){
            Log("HKX live stage 140: INCONCLUSIVE candidate count exceeds logical ID representation; catalog not published");
            return;
        }
        catalog->capacity=*capacity;
        const auto nativeUnique=catalog->ids.size();
        for(auto& [path,widePath]:unmatched){
            const auto id=ale::AdditionalIds::fromOrdinal(catalog->loosePaths.size(),catalog->capacity);
            if(!id){
                Log("HKX live stage 140: INCONCLUSIVE additional ID conversion failed; catalog not published");
                return;
            }
            if(catalog->ids.try_emplace(path,*id).second){
                catalog->names.push_back(std::move(path));
                catalog->loosePaths.push_back(std::move(widePath));
            }
        }
        const auto additional=catalog->names.size()-catalog->nativeCount;
        bool valid=catalog->loosePaths.size()==additional&&additional==unmatched.size();
        for(const auto& [name,id]:catalog->ids){
            std::size_t pos=id;
            if(id>=ale::AdditionalIds::first){
                const auto ordinal=ale::AdditionalIds::ordinal(id,catalog->capacity);
                if(!ordinal||*ordinal>=additional){valid=false;break;}
                pos=catalog->nativeCount+*ordinal;
            }else if(id>=catalog->nativeCount){valid=false;break;}
            if(pos>=catalog->names.size()||NormalizeProducerPath(catalog->names[pos])!=name){valid=false;break;}
        }
        if(!valid){Log("HKX live stage 140: INCONCLUSIVE catalog validation failed");return;}
        {std::scoped_lock lock(producerMutex);producerCatalog=catalog;}
        Log("HKX live stage 140: PASS persistent catalog native="+std::to_string(catalog->nativeCount)+
            " unique native="+std::to_string(nativeUnique)+" unmatched loose paths="+std::to_string(additional)+
            " total="+std::to_string(catalog->names.size())+"; no native registration");
        Log("HKX live stage 139: "+std::string(additional?"OBSERVED":"SKIP")+
            " unmatched replacement assets; not confirmed overflow rejects; scan error="+std::to_string(ec.value()));
        Log("HKX live stage 146: PASS immutable catalog published");
        Log("HKX live stage 147: "+std::string(additional?"PASS":"SKIP")+
            " unmatched path IDs="+std::to_string(additional)+"; not verified OAR rejection");
        Log("ALE additional namespace: capacity="+std::to_string(catalog->capacity)+
            " assigned="+std::to_string(additional)+" native entries excluded="+std::to_string(catalog->nativeCount)+
            " unique unmatched candidates="+std::to_string(unmatched.size())+
            "; inventory only, not playable");
        if(additional)Log("HKX producer first unmatched ID="+std::to_string(ale::AdditionalIds::first)+
            " path="+catalog->names[catalog->nativeCount]);
    }
    std::atomic<int> verifiedProbeIndex{-1};
    unsigned nextLiveProbe=0;
    unsigned activeLiveProbe=0;
    bool liveReload=false;
    bool liveSuiteStarted=false;
    enum class LivePhase { waiting, running, completed, failed };
    LivePhase livePhase=LivePhase::waiting;
    bool liveWaitingLogged=false;
    std::atomic<bool> liveSuiteArmed{false};
    bool ReadSmallString(std::uintptr_t address, std::string& value);
    bool ExecutableInModule(std::uintptr_t address, HMODULE owner);
    void TryProbeLoad(bool usePandora);
    void RunLiveProbeSuite();
    void PollProbeLoad();
    void ObserveProbeOnActivation(const RE::hkbContext& context);
    void InspectPlayerGraphs() {
        if (!nativeEnabled) return;
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) { Log("Native: player unavailable"); return; }
        RE::BSTSmartPointer<RE::BSAnimationGraphManager> manager;
        if (!player->GetAnimationGraphManager(manager) || !manager) {
            Log("Native: graph manager unavailable"); return;
        }
        // Copy only scalar metadata under the manager update lock.
        // No mutation, no binding dereference, no persistent engine pointers.
        std::vector<std::string> lines;
        {
            RE::BSSpinLockGuard guard(manager->GetRuntimeData().updateLock);
            lines.push_back("Native player graph count: " + std::to_string(manager->graphs.size()));
            for (const auto& graph : manager->graphs) {
                if (!graph) continue;
                const auto* setup = graph->characterInstance.setup.get();
                std::string name = graph->projectName.c_str();
                lines.push_back("Native project: " + name);
                if (!setup) { lines.push_back("  setup unavailable"); continue; }
                const auto* data = setup->data.get();
                const auto* strings = data ? data->stringData.get() : nullptr;
                const auto* bindings = setup->animationBindingSet.get();
                lines.push_back(strings ? "  animationNames: " + ArrayInfo(strings->animationNames) : "  animationNames unavailable");
                lines.push_back(bindings ? "  setup binding slots: " + ArrayInfo(bindings->bindings) : "  setup binding set unavailable");
                const auto* variant = graph->characterInstance.animationBindingSet.get();
                if (!variant) {
                    lines.push_back("  character binding variant: null");
                } else {
                    const auto actual = *reinterpret_cast<const std::uintptr_t* const*>(variant);
                    const REL::Relocation<std::uintptr_t> expected{RE::hkbAnimationBindingSet::VTABLE[0]};
                    if (reinterpret_cast<std::uintptr_t>(actual) != expected.address()) {
                        lines.push_back("  character binding variant: non-null, unrecognized vtable; not dereferenced");
                    } else {
                        const auto* set = static_cast<const RE::hkbAnimationBindingSet*>(variant);
                        lines.push_back("  character binding slots: " + ArrayInfo(set->bindings));
                        const auto& slots = set->bindings;
                        if (slots.size() >= 0 && slots.size() <= 2000000 && slots.capacity() >= slots.size() && (slots.size() == 0 || slots.data())) {
                            std::size_t populated = 0;
                            for (std::int32_t i = 0; i < slots.size(); ++i) if (slots[i]) ++populated;
                            lines.push_back("  character non-null slots: " + std::to_string(populated));
                            lines.push_back("  remaining slots vs 65534 reference ceiling: " + std::to_string(65534 - slots.size()));
                        }
                    }
                }
            }
        }
        for (const auto& line : lines) Log(line);
    }

    // Read only bounded instruction windows from known animation functions.
    // No executable writes, trampolines, or calls to these target functions.
    template <class T>
    bool ReadValue(std::uintptr_t address, T& out) noexcept;
    std::array<std::uintptr_t,6> initialLoaderSlots{};
    void SnapshotLoaderEntry(std::uintptr_t address,const std::string& label) {
        const auto base=reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
        if (!address || address<base || !ExecutableInModule(address,::GetModuleHandleW(nullptr))) return;
        std::ostringstream header;
        header<<"HKX loader trace: "<<label<<" RVA=0x"<<std::hex<<address-base;
        Log(header.str());
        // Raw bytes only: not inferred instruction boundaries or calls.
        for (std::size_t offset=0;offset<0x400;offset+=16) {
            std::array<unsigned char,16> bytes{};
            SIZE_T read=0;
            if (!ExecutableInModule(address+offset,::GetModuleHandleW(nullptr)) ||
                !ExecutableInModule(address+offset+15,::GetModuleHandleW(nullptr)) ||
                !::ReadProcessMemory(::GetCurrentProcess(),reinterpret_cast<const void*>(address+offset),
                    bytes.data(),bytes.size(),&read) || read!=bytes.size()) break;
            std::ostringstream line;
            line<<"  loader +"<<std::hex<<std::setw(4)<<std::setfill('0')<<offset<<":";
            for (auto byte:bytes) line<<" "<<std::setw(2)<<static_cast<unsigned>(byte);
            Log(line.str());
        }
    }
    // Retain only bounded owned copies for phase-to-phase identity comparison.
    // SKSE message callbacks and the existing live probe run serially.
    // No executable writes or invocation of the candidate.
    std::vector<unsigned char> converterBaseline,converterPrevious;
    std::uintptr_t converterBaselineRva=0;
    void TraceOriginalLoaderEntries(bool clipProducer=false,
        std::uintptr_t converter=0,std::size_t converterExtent=0,
        const char* phase="LiveProbe") {
        // Recover original vtable pointers from the executable file instead
        // of bypassing Injector's live hooks. Read-only, no invocation.
        wchar_t path[32768]{};
        const auto length=::GetModuleFileNameW(nullptr,path,32768);
        if(!length||length>=32768)return;
        std::ifstream in(fs::path(path),std::ios::binary);
        if(!in)return;
        const auto readAt=[&](std::uint64_t off,void* dst,std::size_t n){
            if(off>0x7fffffffULL||n>0x10000)return false;
            in.clear();in.seekg(static_cast<std::streamoff>(off));
            return bool(in.read(static_cast<char*>(dst),static_cast<std::streamsize>(n)));
        };
        IMAGE_DOS_HEADER dos{};
        IMAGE_NT_HEADERS64 nt{};
        if(!readAt(0,&dos,sizeof(dos))||dos.e_magic!=IMAGE_DOS_SIGNATURE||
            dos.e_lfanew<=0||!readAt(dos.e_lfanew,&nt,sizeof(nt))||
            nt.Signature!=IMAGE_NT_SIGNATURE||nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC||
            nt.FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64||
            nt.FileHeader.NumberOfSections==0||nt.FileHeader.NumberOfSections>96||
            nt.FileHeader.SizeOfOptionalHeader!=sizeof(IMAGE_OPTIONAL_HEADER64))return;
        std::vector<IMAGE_SECTION_HEADER> sections(nt.FileHeader.NumberOfSections);
        if(!readAt(std::uint64_t(dos.e_lfanew)+4+sizeof(IMAGE_FILE_HEADER)+nt.FileHeader.SizeOfOptionalHeader,
            sections.data(),sections.size()*sizeof(IMAGE_SECTION_HEADER)))return;
        auto sectionFor=[&](std::uint64_t rva,std::size_t n)->const IMAGE_SECTION_HEADER*{
            for(const auto& sec:sections)
                if(rva>=sec.VirtualAddress&&rva-sec.VirtualAddress<=sec.SizeOfRawData&&
                    n<=sec.SizeOfRawData-(rva-sec.VirtualAddress))return &sec;
            return nullptr;
        };
        const auto exe=::GetModuleHandleW(nullptr);
        const auto base=reinterpret_cast<std::uintptr_t>(exe);
        if(converter){
            // Compare the bounded source-correlated candidate with the
            // original executable. Matching bytes do not establish ABI
            // semantics or safety of transitive calls.
            const auto rva=converter>=base?converter-base:0;
            const auto* sec=rva&&converterExtent&&converterExtent<=0x8000?
                sectionFor(rva,converterExtent):nullptr;
            bool copied=false,stable=false,match=false,diskStable=false,headersMatch=false;
            bool priorAvailable=false,priorMatch=false,baselineAvailable=false,baselineMatch=false;
            std::size_t differentBytes=0;
            std::uint32_t digest=2166136261u;
            IMAGE_DOS_HEADER loadedDos{};
            IMAGE_NT_HEADERS64 loadedNt{};
            headersMatch=ReadValue(base,loadedDos)&&loadedDos.e_magic==IMAGE_DOS_SIGNATURE&&
                loadedDos.e_lfanew==dos.e_lfanew&&
                ReadValue(base+static_cast<std::uintptr_t>(dos.e_lfanew),loadedNt)&&
                loadedNt.Signature==nt.Signature&&
                loadedNt.FileHeader.Machine==nt.FileHeader.Machine&&
                loadedNt.FileHeader.TimeDateStamp==nt.FileHeader.TimeDateStamp&&
                loadedNt.FileHeader.NumberOfSections==nt.FileHeader.NumberOfSections&&
                loadedNt.OptionalHeader.SizeOfImage==nt.OptionalHeader.SizeOfImage;
            if(sec&&(sec->Characteristics&IMAGE_SCN_MEM_EXECUTE)&&
               rva<nt.OptionalHeader.SizeOfImage&&
               converterExtent<=nt.OptionalHeader.SizeOfImage-rva&&
               ExecutableInModule(converter,exe)&&
               ExecutableInModule(converter+converterExtent-1,exe)){
                std::vector<unsigned char> disk(converterExtent),diskAgain(converterExtent),
                    first(converterExtent),second(converterExtent);
                SIZE_T n=0,m=0;
                copied=readAt(std::uint64_t(sec->PointerToRawData)+rva-sec->VirtualAddress,
                    disk.data(),disk.size())&&
                    ::ReadProcessMemory(::GetCurrentProcess(),reinterpret_cast<const void*>(converter),
                        first.data(),first.size(),&n)&&n==first.size()&&
                    ::ReadProcessMemory(::GetCurrentProcess(),reinterpret_cast<const void*>(converter),
                        second.data(),second.size(),&m)&&m==second.size();
                stable=copied&&first==second;
                diskStable=copied&&readAt(std::uint64_t(sec->PointerToRawData)+rva-sec->VirtualAddress,
                    diskAgain.data(),diskAgain.size())&&diskAgain==disk;
                match=stable&&diskStable&&disk==first;
                if(stable){
                    for(auto byte:first)digest=(digest^byte)*16777619u;
                    if(diskStable)for(std::size_t i=0;i<first.size();++i)
                        if(disk[i]!=first[i])++differentBytes;
                    baselineAvailable=converterBaselineRva==rva&&converterBaseline.size()==first.size();
                    priorAvailable=baselineAvailable&&converterPrevious.size()==first.size();
                    baselineMatch=baselineAvailable&&converterBaseline==first;
                    priorMatch=priorAvailable&&converterPrevious==first;
                    if(!baselineAvailable){converterBaseline=first;converterBaselineRva=rva;}
                    converterPrevious=first;
                }
            }
            std::ostringstream line;
            line<<"HKX live stage 198: "<<(match?"OBSERVED":"INCONCLUSIVE")
                <<" converterRVA=0x"<<std::hex<<rva<<" extent=0x"<<converterExtent
                <<" digest=0x"<<(stable?digest:0u)<<std::dec<<" copied="<<copied
                <<" stable="<<stable<<" diskMatchesLive="<<match
                <<"; identity only, converter not invoked";
            Log(line.str());
            std::ostringstream identity;
            identity<<"HKX live stage 199: "<<(stable&&diskStable&&headersMatch?"OBSERVED":"INCONCLUSIVE")
                <<" phase="<<phase<<" headerMetadataMatch="<<headersMatch
                <<" diskStable="<<diskStable<<" differenceCountKnown="<<(stable&&diskStable)
                <<" differingBytes="<<differentBytes<<" priorAvailable="<<priorAvailable
                <<" priorMatches="<<priorMatch<<" baselineAvailable="<<baselineAvailable
                <<" baselineMatches="<<baselineMatch
                <<"; read-only, no ABI or cause attribution";
            Log(identity.str());
            return;
        }
        const REL::Relocation<std::uintptr_t> loaderVT{RE::VTABLE_AnimationFileManagerSingleton[0]};
        const REL::Relocation<std::uintptr_t> clipVT{RE::VTABLE_hkbClipGenerator[0]};
        const auto table=clipProducer?clipVT.address():loaderVT.address();
        if(table<base)return;
        unsigned found=0;
        for(unsigned slot=clipProducer?23u:1u;slot<=(clipProducer?23u:3u);++slot){
            const auto rva=table-base+slot*8;
            const auto* sec=sectionFor(rva,8);
            std::uint64_t pointer=0;
            if(!sec||!readAt(std::uint64_t(sec->PointerToRawData)+rva-sec->VirtualAddress,&pointer,8)||
                pointer<nt.OptionalHeader.ImageBase)continue;
            const auto target=pointer-nt.OptionalHeader.ImageBase;
            const auto* code=sectionFor(target,16);
            if(!code||!(code->Characteristics&IMAGE_SCN_MEM_EXECUTE)||
                target>=nt.OptionalHeader.SizeOfImage||!ExecutableInModule(base+target,exe))continue;
            std::array<unsigned char,16> disk{},live{};
            if(!readAt(std::uint64_t(code->PointerToRawData)+target-code->VirtualAddress,disk.data(),16)||
                !ReadValue(base+target,live))continue;
            if(clipProducer){
                std::uintptr_t current=0;
                const bool currentRead=ReadValue(table+slot*8,current);
                std::ostringstream line;
                line<<"HKX live stage 196: OBSERVED diskSlot="<<slot<<" originalRVA=0x"<<std::hex<<target
                    <<std::dec<<" currentEntryReadable="<<currentRead
                    <<" currentEntryMatchesOriginal="<<(currentRead&&current==base+target)
                    <<" originalPrefixMatchesDisk="<<(disk==live)
                    <<"; read-only identity, no output ABI or invocation";
                Log(line.str());
            }else{
                Log("HKX original loader slot="+std::to_string(slot)+" disk/live prefix match="+std::to_string(disk==live));
                SnapshotLoaderEntry(base+target,"on-disk original loader slot "+std::to_string(slot));
            }
            ++found;
        }
        if(clipProducer){
            if(!found)Log("HKX live stage 196: INCONCLUSIVE original PE slot unavailable; no invocation");
        }else Log("HKX loader discovery stage 75: "+std::string(found==3?"PASS":"INCONCLUSIVE")+
            " original PE vtable targets="+std::to_string(found)+"; read-only");
    }
    void TraceNativeLoader(const char* phase,bool initial) {
        if (!nativeEnabled) return;
        if(initial)TraceOriginalLoaderEntries();
        const REL::Relocation<std::uintptr_t> vt{RE::VTABLE_AnimationFileManagerSingleton[0]};
        unsigned native=0;
        for (unsigned slot=1;slot<=5;++slot) {
            std::uintptr_t entry=0;
            if (!ReadValue(vt.address()+slot*sizeof(void*),entry) || !entry) continue;
            const bool original=ExecutableInModule(entry,::GetModuleHandleW(nullptr));
            const auto injectorModule=::GetModuleHandleW(L"AnimationInjector.dll");
            const bool injector=injectorModule && ExecutableInModule(entry,injectorModule);
            std::ostringstream line;
            line<<"HKX loader slot: "<<phase<<" slot="<<slot<<" owner="<<
                (original?"SkyrimSE.exe":injector?"AnimationInjector.dll":"unknown")<<
                " address=0x"<<std::hex<<entry;
            Log(line.str());
            if (initial && original) initialLoaderSlots[slot]=entry;
            if (original) { ++native; if (initial || entry!=initialLoaderSlots[slot])
                SnapshotLoaderEntry(entry,std::string(phase)+" slot "+std::to_string(slot)); }
        }
        Log("HKX loader stage 15: "+std::string(native?"PASS":"INCONCLUSIVE")+
            " native vtable entries="+std::to_string(native)+
            "; discovery only, no deserializer identified");
        // Exact direct-call sites from the v0.7.3 slot 4/5 snapshots.
        // Only follow if original opcode and displacement still match.
        if (initial) {
            struct Candidate { std::uintptr_t rva; std::array<unsigned char,5> bytes; };
            constexpr Candidate candidates[]{
                {0xbcc06e,{0xe8,0xad,0x01,0x00,0x00}},
                {0xbcc0f5,{0xe8,0xe6,0x15,0xfe,0xff}},
                {0xbcc3c1,{0xe8,0x1a,0x13,0xfe,0xff}}
            };
            const auto base=reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
            unsigned matched=0;
            for (const auto& candidate:candidates) {
                std::array<unsigned char,5> bytes{};
                if (!ReadValue(base+candidate.rva,bytes) || bytes!=candidate.bytes) continue;
                std::int32_t rel=0; std::memcpy(&rel,bytes.data()+1,4);
                const auto target=base+candidate.rva+5+static_cast<std::intptr_t>(rel);
                if (!ExecutableInModule(target,::GetModuleHandleW(nullptr))) continue;
                ++matched;
                SnapshotLoaderEntry(target,"direct-call candidate");
            }
            Log("HKX loader stage 20: "+std::string(matched?"PASS":"INCONCLUSIVE")+
                " verified call targets="+std::to_string(matched)+"; not a proven deserializer ABI");
        }

    }

    void SnapshotNativeCode(const char* phase) {
        if (!nativeEnabled) return;
        struct Target { std::uint64_t id; const char* name; };
        constexpr Target targets[] = {
            {59252, "hkbClipGenerator::Activate"},
            {63850, "post animation load (OAR reference)"},
            {63559, "BShkbAnimationGraph related"},
            {63600, "GetHashedAnimFromAnimIndex"},
            {63942, "CreateSynchronizedClipBindings"},
            {63332, "hkbCharacter related"},
            {63058, "BSSynchronizedClipGenerator related"}
        };
        const auto base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
        Log(std::string("Native code snapshot: ") + phase);
        TraceNativeLoader(phase,std::string_view(phase)=="PostLoad");
        for (const auto& target : targets) {
            const REL::Relocation<std::uintptr_t> function{REL::ID(target.id)};
            const auto address = function.address();
            if (!base || address < base) {
                Log(std::string("  Invalid address: ") + target.name);
                continue;
            }
            std::ostringstream header;
            header << target.name << " ID=" << target.id << " RVA=0x" << std::hex << address - base;
            Log(header.str());
            constexpr std::size_t window = 0x400;
            std::array<unsigned char, 16> bytes{};
            for (std::size_t offset = 0; offset < window; offset += bytes.size()) {
                const auto at = address + offset;
                MEMORY_BASIC_INFORMATION mbi{};
                if (!::VirtualQuery(reinterpret_cast<const void*>(at), &mbi, sizeof(mbi)) ||
                    mbi.State != MEM_COMMIT || reinterpret_cast<std::uintptr_t>(mbi.AllocationBase) != base ||
                    (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) ||
                    !(mbi.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) {
                    Log("  Stopped: region is not readable executable image memory");
                    break;
                }
                SIZE_T read = 0;
                if (!::ReadProcessMemory(::GetCurrentProcess(), reinterpret_cast<const void*>(at), bytes.data(), bytes.size(), &read) || read != bytes.size()) {
                    Log("  Stopped: instruction read failed");
                    break;
                }
                std::ostringstream line;
                line << "  +" << std::hex << std::setfill('0') << std::setw(4) << offset << ":";
                for (auto byte : bytes) line << ' ' << std::setw(2) << static_cast<unsigned int>(byte);
                Log(line.str());
            }
        }
        Log("Native code snapshot complete");
    }

    void AuditNativeIndexSites(const char* phase) {
        if (!nativeEnabled) return;
        struct Site { std::uint64_t id; std::size_t offset; const char* purpose;
            std::array<unsigned char,5> bytes; std::size_t length; };
        constexpr Site sites[]={
            {59252,0xe6,"clip invalid sentinel",{0x66,0x83,0x7b,0x70,0xff},5},
            {59252,0x160,"clip index read",{0x0f,0xb7,0x4b,0x70,0},4},
            {59252,0x175,"clip index narrowing",{0x48,0x0f,0xb7,0xc9,0},4},
            {63600,0x0c,"hash lookup index narrowing",{0x0f,0xb7,0xc2,0,0},3},
            {63559,0x3c,"graph index narrowing",{0x0f,0xb7,0xc2,0,0},3},
            {63559,0x21a,"sync index read",{0x41,0x0f,0xb7,0x87,0x28},5},
            {63942,0x14e,"sync clip index read",{0x0f,0xb7,0x40,0x70,0},4},
            {63332,0x47,"paired clip index read",{0x44,0x0f,0xb7,0x40,0x70},5},
            {63332,0x17a,"sync cleanup index read",{0x0f,0xb7,0x8a,0x28,0x01},5}
        };
        unsigned matches=0;
        for (const auto& site:sites) {
            const REL::Relocation<std::uintptr_t> fn{REL::ID(site.id)};
            std::array<unsigned char,5> actual{};
            SIZE_T n=0;
            const auto at=fn.address()+site.offset;
            const bool readable=::ReadProcessMemory(::GetCurrentProcess(),
                reinterpret_cast<const void*>(at),actual.data(),site.length,&n) && n==site.length;
            const bool match=readable && std::equal(actual.begin(),actual.begin()+site.length,site.bytes.begin());
            const bool widened=readable && site.id==59252 && site.offset==0x175 && actual[0]==0x90 && actual[1]==0x90 && actual[2]==0x89 && actual[3]==0xc9;
            matches+=match?1:0;
            std::ostringstream line;
            line<<"Sidecar native audit "<<phase<<" ID="<<site.id<<" +0x"<<std::hex<<site.offset
                <<" "<<site.purpose<<" "<<(match?"MATCH":widened?"WIDENED BY ALE (verify full block)":readable?"CHANGED/UNKNOWN":"UNREADABLE")<<" bytes=";
            if (readable) for (std::size_t j=0;j<site.length;++j)
                line<<std::setw(2)<<std::setfill('0')<<static_cast<unsigned>(actual[j])<<" ";
            Log(line.str());
        }
        Log("Sidecar native audit: "+std::string(phase)+" "+std::to_string(matches)+"/"+
            std::to_string(std::size(sites))+" reference byte anchors matched; read-only, not complete coverage");
    }

    // Keep both OAR unsigned signatures intact for Animation Injector.
    // Intercept AFTER the existing bounds check and narrowing, at +179.
    // Replay the native array access and test, with test last to restore flags.
    constexpr std::array<unsigned char,34> activationLookupOriginal{
        0x0f,0xb7,0x4b,0x70,0x4c,0x89,0xac,0x24,0x20,0x01,0x00,0x00,
        0x3b,0x4a,0x18,0x7d,0x17,0x48,0x8b,0x42,0x10,
        0x48,0x0f,0xb7,0xc9,0x4c,0x8b,0x2c,0xc8,0x4d,0x85,0xed,0x74,0x09
    };
    struct alignas(8) ReaderTelemetry {
        volatile LONG hits;
        volatile LONG selected;
        std::uintptr_t privateArray;
        std::uint32_t nativeIndex;
        std::uint32_t extendedID;
        std::uintptr_t extendedWrapper;
    };
    static_assert(offsetof(ReaderTelemetry,privateArray)==8);
    static_assert(offsetof(ReaderTelemetry,nativeIndex)==16);
    static_assert(offsetof(ReaderTelemetry,extendedID)==20);
    static_assert(offsetof(ReaderTelemetry,extendedWrapper)==24);
    ReaderTelemetry* readerTelemetry=nullptr;
    std::uintptr_t readerStub=0;
    bool readerInstalled=false;
    bool donorEnabled=false;
    ale::donor::Gate* donorGate=nullptr;
    static_assert(sizeof(ReaderTelemetry)==ale::donor::gateOffset-ale::donor::telemetryOffset);
    // The exact same lookup core is used in the native detour and private
    // executable test. The live descriptor is permanently zero: no engine
    // array can match its privateArray. No live pointer is published.
    constexpr std::size_t kReaderDataOffset=80;
    std::array<unsigned char,112> BuildReaderCode(std::uintptr_t resume) {
        std::array<unsigned char,112> code{};
        const unsigned char core[]{
            0x4c,0x8b,0x2c,0xc8,                 // mov r13,[rax+rcx*8]
            0x48,0x3b,0x05,0x4d,0,0,0,          // cmp rax,[rip+77] -> +88
            0x75,0x1d,                           // jne +42
            0x3b,0x0d,0x4d,0,0,0,               // cmp ecx,[rip+77] -> +96
            0x75,0x15,                           // jne +42
            0x81,0x3d,0x45,0,0,0,0,0,1,0,       // cmp dword [rip+69],65536 -> +100
            0x75,0x09,                           // jne +42
            0x4c,0x8b,0x2d,0x40,0,0,0,          // mov r13,[rip+64] -> +104
            0x90,0x90,                           // padding
            0x89,0x0d,0x24,0,0,0,               // selected +84
            0xf0,0xff,0x05,0x19,0,0,0,          // hits +80
            0x4d,0x85,0xed,                      // test r13,r13
            0xff,0x25,0,0,0,0                    // jump through +64
        };
        static_assert(sizeof(core)==64);
        std::copy(std::begin(core),std::end(core),code.begin());
        std::memcpy(code.data()+64,&resume,8);
        return code;
    }
    std::array<unsigned char,34> ReaderPatchedBlock() {
        auto bytes=activationLookupOriginal;
        const REL::Relocation<std::uintptr_t> fn{REL::ID(59252)};
        const auto displacement=static_cast<std::int32_t>(
            static_cast<std::intptr_t>(readerStub)-static_cast<std::intptr_t>(fn.address()+0x17e));
        bytes[25]=0xe9;
        std::memcpy(bytes.data()+26,&displacement,4);
        bytes[30]=bytes[31]=0x90;
        return bytes;
    }
    bool ReadActivationBlock(std::array<unsigned char,34>& actual) {
        const REL::Relocation<std::uintptr_t> fn{REL::ID(59252)};
        SIZE_T n=0;
        return ::ReadProcessMemory(::GetCurrentProcess(),reinterpret_cast<const void*>(fn.address()+0x160),
            actual.data(),actual.size(),&n) && n==actual.size();
    }
    void ReportUnsignedSignature(const char* phase) {
        std::array<unsigned char,34> actual{};
        const bool readable=ReadActivationBlock(actual);
        const bool match=readable && actual[0]==0x0f && actual[1]==0xb7 &&
            actual[22]==0x0f && actual[23]==0xb7;
        Log("Sidecar compatibility: "+std::string(phase)+" unsigned signature "+
            (match?"PASS":"FAIL/UNKNOWN")+"; Animation Injector detection bytes unchanged by ALE");
    }
    void InstallNativeReader() {
        if (!nativeEnabled || readerInstalled) return;
        const REL::Relocation<std::uintptr_t> fn{REL::ID(59252)};
        const auto site=fn.address()+0x179;
        const auto cell=fn.address()+0x178;
        std::array<unsigned char,34> actual{};
        if ((cell&7) || !ExecutableInModule(site,::GetModuleHandleW(nullptr)) ||
            !ReadActivationBlock(actual) || actual!=activationLookupOriginal) {
            Log("Sidecar batch stage 1: SKIP full unsigned lookup block mismatch"); return;
        }
        auto& trampoline=SKSE::GetTrampoline();
        const std::size_t allocation=donorEnabled?sizeof(ale::donor::Image)+7:119;
        if (trampoline.free_size()<allocation) {
            Log("Sidecar batch stage 1: SKIP insufficient trampoline"); return;
        }
        auto* raw=static_cast<unsigned char*>(trampoline.allocate(allocation));
        if (!raw) { Log("Sidecar batch stage 1: SKIP allocation failed"); return; }
        const auto rawAddress=reinterpret_cast<std::uintptr_t>(raw);
        readerStub=(rawAddress+7u)&~std::uintptr_t{7};
        auto* memory=reinterpret_cast<unsigned char*>(readerStub);
        const auto delta=static_cast<std::intptr_t>(readerStub)-static_cast<std::intptr_t>(site+5);
        Log("Sidecar trampoline: raw="+std::to_string(rawAddress)+" aligned="+
            std::to_string(readerStub)+" rel32="+std::to_string(delta));
        if (delta < -2147483647LL-1 || delta>2147483647LL) {
            Log("Sidecar batch stage 1: SKIP rel32 out of range"); return;
        }
        std::size_t length=0;
        if(donorEnabled) {
            const auto code=ale::donor::build(fn.address()+0x180);
            length=code.size();
            std::memcpy(memory,code.data(),length);
            readerTelemetry=reinterpret_cast<ReaderTelemetry*>(memory+ale::donor::telemetryOffset);
        } else {
            const auto code=BuildReaderCode(fn.address()+0x180);
            length=code.size();
            std::memcpy(memory,code.data(),length);
            readerTelemetry=reinterpret_cast<ReaderTelemetry*>(memory+kReaderDataOffset);
        }
        if (!::FlushInstructionCache(::GetCurrentProcess(),memory,length)) {
            readerTelemetry=nullptr; Log("Sidecar batch stage 1: SKIP stub flush failed"); return;
        }
        const auto patch=ReaderPatchedBlock();
        LONG64 expected=0,desired=0;
        std::memcpy(&expected,actual.data()+24,8);
        std::memcpy(&desired,patch.data()+24,8);
        DWORD old=0;
        if (!::VirtualProtect(reinterpret_cast<void*>(cell),8,PAGE_EXECUTE_READWRITE,&old)) {
            readerTelemetry=nullptr; Log("Sidecar batch stage 1: SKIP protection failed"); return;
        }
        const bool wrote=::InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(cell),
            desired,expected)==expected;
        const bool flushed=!wrote || ::FlushInstructionCache(::GetCurrentProcess(),
            reinterpret_cast<void*>(cell),8)!=0;
        DWORD ignored=0;
        const bool restored=::VirtualProtect(reinterpret_cast<void*>(cell),8,old,&ignored)!=0;
        readerInstalled=wrote;
        if(donorEnabled && wrote && flushed && restored)
            donorGate=reinterpret_cast<ale::donor::Gate*>(memory+ale::donor::gateOffset);
        if (!wrote) readerTelemetry=nullptr;
        Log("Sidecar batch stage 1: "+std::string(wrote&&flushed&&restored?"PASS":wrote?"WARNING":"SKIP")+
            " native binding lookup detour +0x179; flush="+(flushed?"ok":"FAILED")+
            " restore="+(restored?"ok":"FAILED")+"; both unsigned signatures preserved");
    }
    bool VerifyNativeReader() {
        if (!readerInstalled) return false;
        std::array<unsigned char,34> actual{};
        return ReadActivationBlock(actual) && actual==ReaderPatchedBlock();
    }
    void ReportNativeReader() {
        if (!readerInstalled || !readerTelemetry) { Log("Sidecar batch stage 2: SKIP reader not installed"); return; }
        if (!VerifyNativeReader()) { Log("Sidecar batch stage 2: FAIL lookup bytes changed"); return; }
        const auto hits=::InterlockedCompareExchange(&readerTelemetry->hits,0,0);
        const auto index=::InterlockedCompareExchange(&readerTelemetry->selected,0,0);
        Log("Sidecar batch stage 2: "+std::string(hits>0?"PASS":"WAIT")+
            " native binding lookup hits="+std::to_string(hits)+" last selected="+std::to_string(index)+
            "; telemetry is global, not paired to a clip");
    }

    // Observe native binding lookup on actual clip activation. Never mutate a clip or binding.
    using ActivateFn = void (*)(RE::hkbClipGenerator*, const RE::hkbContext&);
    std::atomic<ActivateFn> previousActivate{nullptr};
    std::atomic<unsigned> activationSamples{0};
    constexpr unsigned kSampleLimit = 48;

    template <class T>
    bool ReadValue(std::uintptr_t address, T& out) noexcept {
        SIZE_T n = 0;
        return address && ::ReadProcessMemory(::GetCurrentProcess(),
            reinterpret_cast<const void*>(address), &out, sizeof(out), &n) && n == sizeof(out);
    }

    std::string ObserveBinding(RE::hkbClipGenerator* clip, const RE::hkbContext& context) {
        std::uint16_t index = 0xffff;
        if (!clip || !ReadValue(reinterpret_cast<std::uintptr_t>(clip) + 0x70, index))
            return "clip index unreadable";
        std::string result = "index=" + std::to_string(index);
        if (index == 0xffff) return result + " invalid sentinel";
        if (!context.character) return result + " character unavailable";
        std::uintptr_t set = 0, vtable = 0, array = 0;
        std::int32_t count = 0;
        const auto character = reinterpret_cast<std::uintptr_t>(context.character);
        if (!ReadValue(character + 0x68, set) || !set || !ReadValue(set, vtable))
            return result + " character binding unavailable";
        const REL::Relocation<std::uintptr_t> expected{RE::hkbAnimationBindingSet::VTABLE[0]};
        if (vtable != expected.address()) return result + " unrecognized binding type";
        if (!ReadValue(set + 0x10, array) || !ReadValue(set + 0x18, count) ||
            count < 0 || count > 2000000 || (count && !array))
            return result + " invalid binding array";
        result += " slots=" + std::to_string(count);
        if (index >= count) return result + " out of bounds";
        std::uintptr_t binding = 0;
        if (!ReadValue(array + static_cast<std::uintptr_t>(index) * 8, binding))
            return result + " slot unreadable";
        return result + (binding ? " slot non-null" : " slot null");
    }

    // Observe real activation inputs only during the existing bounded hook.
    // These are call-scoped numeric identities, not graph generation proofs.
    bool CaptureClipIdentity(RE::hkbClipGenerator* clip,const RE::hkbContext& ctx,
        std::uint64_t scope,ale::ClipSidecar::Identity& key,std::uint16_t& index) {
        const auto address=reinterpret_cast<std::uintptr_t>(clip);
        std::uintptr_t character=0,behavior=0,set=0,vt=0;
        if (!address || !ReadValue(reinterpret_cast<std::uintptr_t>(&ctx),character) ||
            !ReadValue(reinterpret_cast<std::uintptr_t>(&ctx)+8,behavior) ||
            !character || !behavior || !ReadValue(address+0x70,index) || index>=65534 ||
            !ReadValue(character+0x68,set) || !set || !ReadValue(set,vt)) return false;
        const REL::Relocation<std::uintptr_t> expected{RE::hkbAnimationBindingSet::VTABLE[0]};
        if (vt!=expected.address()) return false;
        key={address,character,behavior,set,scope};
        return true;
    }

    void ObserveActiveMapping(const ale::ClipSidecar::Identity& key,std::uint16_t before,
        RE::hkbClipGenerator* clip,const RE::hkbContext& context);
    struct ActivationScope {
        ale::ClipSidecar::Identity key{};
        std::uint16_t source=0xffff;
        std::uint32_t testID=0;
    };
    thread_local const ActivationScope* activeScope=nullptr;
    struct ActivationScopeGuard {
        const ActivationScope* previous;
        explicit ActivationScopeGuard(const ActivationScope* scope):previous(activeScope){activeScope=scope;}
        ~ActivationScopeGuard(){activeScope=previous;}
    };
    // Bounded read-only lifecycle inventory. CommonLibSSE-NG v3.7.0
    // hkbNode declares Activate=4, Update=5, Deactivate=7.
    // Inspect the currently chained targets, never call a guessed signature.
    void ActivationObserver(RE::hkbClipGenerator*,const RE::hkbContext&);
    std::atomic<ActivateFn> previousDeactivate{nullptr};
    // Fixed capacity diagnostic tickets, not owning native objects.
    struct LifecycleTicket {std::uintptr_t clip=0,character=0;std::uint64_t serial=0;std::shared_ptr<const void> lease;};
    std::array<LifecycleTicket,48> lifecycleTickets{};
    std::mutex lifecycleMutex;
    std::atomic<unsigned> lifecycleMatched{0};
    std::shared_ptr<const void> diagnosticLease;
    std::atomic<bool> diagnosticLeaseReady{false};
    unsigned lateTicketCount=0;
    void DonorActivate(ActivateFn,RE::hkbClipGenerator*,const RE::hkbContext&);
    bool BeginDonorEnd(RE::hkbClipGenerator*,const RE::hkbContext&) noexcept;
    void FinishDonorEnd() noexcept;
    void DeactivationObserver(RE::hkbClipGenerator* clip,const RE::hkbContext& ctx){
        const auto original=previousDeactivate.load(std::memory_order_acquire);
        const auto address=reinterpret_cast<std::uintptr_t>(clip);
        std::uintptr_t character=0;
        ReadValue(reinterpret_cast<std::uintptr_t>(&ctx),character);
        LifecycleTicket ticket{};
        {
            std::scoped_lock lock(lifecycleMutex);
            for(auto& t:lifecycleTickets)if(t.clip==address&&t.character==character&&t.serial){
                ticket=t;t={};break;
            }
        }
        // Do not hold a lock across the original hook or read clip memory
        // after teardown. HipGuard's outer hook remains in the chain.
        const bool ending=donorEnabled && BeginDonorEnd(clip,ctx);
        original(clip,ctx);
        if(ending)FinishDonorEnd();
        if(ticket.lease){
            ticket.lease.reset();
            try{Log("HKX live stage 141: OBSERVED independent payload handle released after original deactivation chain");}catch(...){}
        }
        if(ticket.serial){
            lifecycleMatched.fetch_add(1,std::memory_order_relaxed);
            try{Log("HKX live stage 126: OBSERVED matched activation/deactivation serial="+std::to_string(ticket.serial)+
                "; original chain returned, no native ownership proof");}catch(...){}
        }
    }
    void InstallDeactivationObserver(){
        if(!nativeEnabled||previousDeactivate.load(std::memory_order_acquire))return;
        const REL::Relocation<std::uintptr_t> table{RE::VTABLE_hkbClipGenerator[0]};
        const auto cell=table.address()+7*sizeof(std::uintptr_t);
        std::uintptr_t prior=0;
        // Install only over the Injector ABI verified in ClipHooks.cpp.
        // If HipGuard is already outermost, skip instead of rewriting its DLL.
        if(!ReadValue(cell,prior)||!ExecutableInModule(prior,::GetModuleHandleW(L"AnimationInjector.dll"))){
            Log("HKX live stage 125: SKIP unknown or already wrapped deactivation entry");return;
        }
        previousDeactivate.store(reinterpret_cast<ActivateFn>(prior),std::memory_order_release);
        DWORD prot=0;
        if(!::VirtualProtect(reinterpret_cast<void*>(cell),sizeof(void*),PAGE_READWRITE,&prot)){
            previousDeactivate.store(nullptr,std::memory_order_release);return;
        }
        auto observed=::InterlockedCompareExchangePointer(reinterpret_cast<void* volatile*>(cell),
            reinterpret_cast<void*>(&DeactivationObserver),reinterpret_cast<void*>(prior));
        DWORD ignored=0;
        const bool restored=::VirtualProtect(reinterpret_cast<void*>(cell),sizeof(void*),prot,&ignored)!=0;
        if(observed!=reinterpret_cast<void*>(prior)){
            previousDeactivate.store(nullptr,std::memory_order_release);
            Log("HKX live stage 125: SKIP deactivation slot changed");
        }else Log("HKX live stage 125: PASS installed read-only observer chained to Injector");
        if(!restored)Log("HKX live stage 125: WARNING page protection restore failed");
    }
    std::atomic<bool> lifecycleCaptured{false};
    // Resolve image ownership and bounded direct/indirect jump stubs.
    // No calls to discovered addresses, and no assumptions about hook ABI.
    bool AuditLifecycleTarget(std::uintptr_t entry,unsigned slot) {
        for(unsigned hop=0;hop<4&&entry;++hop){
            MEMORY_BASIC_INFORMATION info{};
            if(!::VirtualQuery(reinterpret_cast<const void*>(entry),&info,sizeof(info))||
                info.State!=MEM_COMMIT||(info.Protect&(PAGE_GUARD|PAGE_NOACCESS))||
                !(info.Protect&(PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY)))return false;
            if(info.Type==MEM_IMAGE){
                wchar_t path[1024]{};
                const auto module=reinterpret_cast<HMODULE>(info.AllocationBase);
                const auto n=::GetModuleFileNameW(module,path,1024);
                if(n&&n<1024){
                    Log("HKX lifecycle owner slot="+std::to_string(slot)+" hop="+std::to_string(hop)+
                        " module="+fs::path(path).filename().string()+
                        " RVA="+std::to_string(entry-reinterpret_cast<std::uintptr_t>(module)));
                    if(module==::GetModuleHandleW(nullptr))SnapshotLoaderEntry(entry,"native clip lifecycle consumer "+std::to_string(slot));
                    return true;
                }
            }
            std::array<unsigned char,14> code{};
            if(!ReadValue(entry,code))return false;
            std::int32_t disp=0;
            std::uintptr_t next=0;
            if(code[0]==0xe9){
                std::memcpy(&disp,code.data()+1,4);
                next=static_cast<std::uintptr_t>(static_cast<std::intptr_t>(entry+5)+disp);
            }else if(code[0]==0xff&&code[1]==0x25){
                std::memcpy(&disp,code.data()+2,4);
                ReadValue(static_cast<std::uintptr_t>(static_cast<std::intptr_t>(entry+6)+disp),next);
            }else if(code[0]==0x48&&code[1]==0xb8&&code[10]==0xff&&code[11]==0xe0){
                std::memcpy(&next,code.data()+2,8);
            }
            Log("HKX lifecycle trampoline slot="+std::to_string(slot)+" hop="+std::to_string(hop)+
                " address="+std::to_string(entry)+" next="+std::to_string(next));
            if(!next||next==entry)return false;
            entry=next;
        }
        return false;
    }
    // CommonLib v3.7.0 labels virtual slot 0x17 Generate. Its
    // declaration is NOT a validated output ABI. Record only a bounded
    // native image function range; do not call or replace the entry.
    void AuditClipProducer(){
        const REL::Relocation<std::uintptr_t> table{RE::VTABLE_hkbClipGenerator[0]};
        const auto module=::GetModuleHandleW(nullptr);
        const auto base=reinterpret_cast<std::uintptr_t>(module);
        TraceOriginalLoaderEntries(true);
        std::uintptr_t entry=0;
        if(!ReadValue(table.address()+0x17*8,entry)||!entry){
            Log("HKX live stage 194: INCONCLUSIVE Generate slot unreadable or null; no invocation");return;
        }
        if(!ExecutableInModule(entry,module)){
            MEMORY_BASIC_INFORMATION region{};
            const bool queried=::VirtualQuery(reinterpret_cast<const void*>(entry),&region,sizeof(region))==sizeof(region);
            std::string owner="unknown";
            if(queried&&region.Type==MEM_IMAGE){
                wchar_t path[1024]{};
                const auto n=::GetModuleFileNameW(reinterpret_cast<HMODULE>(region.AllocationBase),path,1024);
                if(n&&n<1024)owner=fs::path(path).filename().string();
            }
            Log("HKX live stage 194: INCONCLUSIVE Generate entry not direct native image; owner="+owner+
                " regionType="+std::to_string(queried?region.Type:0)+
                " protection="+std::to_string(queried?region.Protect:0)+
                "; no hook or invocation");
            return;
        }
        DWORD64 imageBase=0;
        const auto fn=::RtlLookupFunctionEntry(static_cast<DWORD64>(entry),&imageBase,nullptr);
        if(!fn||imageBase!=base||fn->EndAddress<=fn->BeginAddress||
           entry!=base+fn->BeginAddress||fn->EndAddress-fn->BeginAddress>0x8000u){
            Log("HKX live stage 194: INCONCLUSIVE Generate function range unavailable; no invocation");return;
        }
        const auto extent=fn->EndAddress-fn->BeginAddress;
        std::ostringstream line;
        line<<"HKX live stage 194: OBSERVED candidate=Generate slot=23 RVA=0x"<<std::hex
            <<fn->BeginAddress<<" extent=0x"<<extent<<"; function boundary metadata, output ABI unverified";
        Log(line.str());
        // Reuse bounded existing read-only trace mechanism for the native
        // code prefix. Its fixed window is diagnostic, not a disassembly.
        SnapshotLoaderEntry(entry,"clip producer Generate candidate");
    }
    // Source lead from OAR's ActiveAnimationPreview and Offsets.h:
    // independent raw tracks can be converted to bone-indexed output
    // without replacing the Generate chain. The source's scratch/coverage
    // argument and the exact engine output semantics are still unresolved.
    // Only inspect the candidate on the already supported runtime.
    void AuditBoneConverter(const char* phase="LiveProbe"){
        if(!nativeEnabled)return;
        const auto exe=::GetModuleHandleW(nullptr);
        const auto base=reinterpret_cast<std::uintptr_t>(exe);
        const REL::Relocation<std::uintptr_t> converter{REL::ID(60005)};
        const auto address=converter.address();
        DWORD64 image=0;
        const auto range=ExecutableInModule(address,exe)?
            ::RtlLookupFunctionEntry(static_cast<DWORD64>(address),&image,nullptr):nullptr;
        if(!range||image!=base||range->EndAddress<=range->BeginAddress||
           address!=base+range->BeginAddress||range->EndAddress-range->BeginAddress>0x8000u){
            Log("HKX live stage 197: INCONCLUSIVE source-correlated bone converter range unavailable; no invocation");
            return;
        }
        const auto extent=range->EndAddress-range->BeginAddress;
        std::ostringstream line;
        line<<"HKX live stage 197: OBSERVED candidate=ConvertTrackPoseToBonePose RVA=0x"
            <<std::hex<<range->BeginAddress<<" extent=0x"<<extent
            <<" phase="<<phase<<"; output and scratch ABI unverified, no invocation";
        Log(line.str());
        TraceOriginalLoaderEntries(false,address,extent,phase);
    }
    void AuditClipLifecycle() {
        if(lifecycleCaptured.exchange(true))return;
        AuditClipProducer();
        AuditBoneConverter();
        const REL::Relocation<std::uintptr_t> table{RE::VTABLE_hkbClipGenerator[0]};
        unsigned valid=0;
        for(unsigned slot:std::array<unsigned,4>{0,4,5,7}){
            std::uintptr_t entry=0;
            if(!ReadValue(table.address()+8*slot,entry)||!entry)continue;
            const bool native=ExecutableInModule(entry,::GetModuleHandleW(nullptr));
            const bool injector=ExecutableInModule(entry,::GetModuleHandleW(L"AnimationInjector.dll"));
            const bool oar=ExecutableInModule(entry,::GetModuleHandleW(L"OpenAnimationReplacer.dll"));
            const bool owner=AuditLifecycleTarget(entry,slot);
            if(owner)++valid;
            if(slot==5||slot==7)Log("HKX live stage "+std::to_string(slot==5?99:100)+": "+
                std::string(owner?"PASS":"INCONCLUSIVE")+" consumer ownership inventory; not hooked");
            Log("HKX lifecycle slot="+std::to_string(slot)+" native="+std::to_string(native)+
                " injector="+std::to_string(injector)+" oar="+std::to_string(oar));

        }
        const auto hip=reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(L"HipGuard.dll"));
        std::uintptr_t act=0,deact=0,priorAct=0,priorDeact=0;
        constexpr std::array<unsigned char,22> actPrefix{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xda,0x48,0x8b,0xf9,0xff,0x15,0x02,0x06,0x13,0x00};
        constexpr std::array<unsigned char,22> deactPrefix{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xda,0x48,0x8b,0xf9,0xff,0x15,0xda,0x05,0x13,0x00};
        std::array<unsigned char,22> a{},d{};
        const bool matched=hip&&ReadValue(table.address()+32,act)&&ReadValue(table.address()+56,deact)&&
            act==hip+0x14c60&&deact==hip+0x14c90&&ReadValue(act,a)&&ReadValue(deact,d)&&a==actPrefix&&d==deactPrefix&&
            ReadValue(hip+0x145278,priorAct)&&ReadValue(hip+0x145280,priorDeact)&&priorAct&&priorDeact;
        if(matched){AuditLifecycleTarget(priorAct,4);AuditLifecycleTarget(priorDeact,7);}
        Log("HKX live stage 125 chain: "+std::string(matched&&priorDeact==reinterpret_cast<std::uintptr_t>(&DeactivationObserver)?"PASS":"OBSERVED")+" HipGuard saved deactivation entry checked");
        Log("HKX live stage 112: "+std::string(matched?"PASS":"SKIP")+
            " HipGuard 0.7.12 binary wrapper and saved-chain pointers inspected; no hook modifications");
        Log("HKX live stage 92: "+std::string(valid==4?"PASS":"INCONCLUSIVE")+
            " lifecycle vtable inventory only; no deactivation hook");
    }
    // Targeted read-only logging inside the already installed activation
    // observer. No additional hooks, playback changes or retained clip pointers.
    std::atomic<unsigned> idlePilotSamples{0};
    constexpr unsigned kIdlePilotLimit=24;
    std::string PilotString(const char* value) {
        if(!value)return {};
        std::string copy(value);
        if(copy.size()>4096)return {};
        for(auto& ch:copy)if(ch=='\r'||ch=='\n')ch=' ';
        return copy;
    }
    bool PilotFile(std::string_view value,const char* expected) {
        const auto slash=value.find_last_of("/\\");
        const auto leaf=slash==std::string_view::npos?value:value.substr(slash+1);
        return _stricmp(std::string(leaf).c_str(),expected)==0;
    }
    OAR_API::Animations::IAnimationsInterface1* IdlePilotOarAPI() {
        // The pinned OAR public API explicitly supports external plugin queries.
        // Only call from existing activation observation, after plugin load.
        static auto* api=[]()->OAR_API::Animations::IAnimationsInterface1*{
            const auto module=::GetModuleHandleW(L"OpenAnimationReplacer.dll");
            if(!module)return nullptr;
            const auto request=reinterpret_cast<OAR_API::Animations::_RequestPluginAPI_Animations>(
                ::GetProcAddress(module,"RequestPluginAPI_Animations"));
            if(!request)return nullptr;
            const auto* declaration=SKSE::PluginDeclaration::GetSingleton();
            if(!declaration)return nullptr;
            return request(OAR_API::Animations::InterfaceVersion::V1,
                declaration->GetName().data(),declaration->GetVersion());
        }();
        return api;
    }
    struct IdlePilotInput {
        unsigned serial=0;
        bool selected=false;
        std::string clipName,animationName,project;
        std::uint16_t index=0xffff;
    };
    IdlePilotInput BeginIdlePilot(RE::hkbClipGenerator* clip,const RE::hkbContext& context) noexcept {
        IdlePilotInput result;
        try{
            if(!clip||idlePilotSamples.load(std::memory_order_relaxed)>=kIdlePilotLimit)return result;
            result.clipName=PilotString(clip->name.c_str());
            result.animationName=PilotString(clip->animationName.c_str());
            if(!PilotFile(result.animationName,"Q7_Idle.hkx")&&
               !PilotFile(result.animationName,"MT_Idle.hkx")&&
               _stricmp(result.clipName.c_str(),"MT_Idle")!=0)return result;
            auto n=idlePilotSamples.load(std::memory_order_relaxed);
            while(n<kIdlePilotLimit&&!idlePilotSamples.compare_exchange_weak(n,n+1,std::memory_order_relaxed)){}
            if(n>=kIdlePilotLimit)return result;
            result.serial=n;
            result.index=clip->animationBindingIndex;
            if(context.character&&context.character->setup){
                const auto* data=context.character->setup->data.get();
                const auto* strings=data?data->stringData.get():nullptr;
                if(strings)result.project=PilotString(strings->name.c_str());
            }
            result.selected=true;
            Log("ALE idle pilot #"+std::to_string(n)+" before: project="+result.project+
                " clip="+result.clipName+" animation="+result.animationName+
                " index="+std::to_string(result.index));
        }catch(...){}
        return result;
    }
    void EndIdlePilot(const IdlePilotInput& input,RE::hkbClipGenerator* clip,
                      const RE::hkbContext& context) noexcept {
        if(!input.selected||!clip)return;
        try{
            auto* api=IdlePilotOarAPI();
            std::string replacement,variant,submod,mod;
            if(api){
                const auto info=api->GetCurrentReplacementAnimationInfo(clip);
                replacement=PilotString(info.animationPath.c_str());
                variant=PilotString(info.variantFilename.c_str());
                submod=PilotString(info.subModName.c_str());
                mod=PilotString(info.modName.c_str());
            }
            const auto after=PilotString(clip->animationName.c_str());
            const auto* control=clip->animationControl.get();
            const auto* binding=control?control->binding:nullptr;
            const auto* animation=binding?binding->animation.get():nullptr;
            const bool pilotPath=PilotFile(input.animationName,"Q7_Idle.hkx")||PilotFile(after,"Q7_Idle.hkx");
            const char* classification=!api?"OAR_API_UNAVAILABLE":
                !replacement.empty()?"OAR_REPLACEMENT_ACTIVE":
                !pilotPath?"ORIGINAL_IDLE_NOT_PILOT":
                !animation?"PILOT_CONTROL_NOT_READY":
                clip->animationBindingIndex!=0xffff?"PILOT_INDEXED_CONTROL_PRESENT":
                "PILOT_SENTINEL_CONTROL_PRESENT";
            std::ostringstream out;
            out<<"ALE idle pilot #"<<input.serial<<" after: project="<<input.project
               <<" clip="<<input.clipName<<" animation="<<after
               <<" index="<<clip->animationBindingIndex
               <<" oarAPI="<<(api?"available":"unavailable")
               <<" oarReplacement="<<(replacement.empty()?"<none reported>":replacement)
               <<" oarVariant="<<variant<<" oarSubmod="<<submod<<" oarMod="<<mod
               <<" control="<<(control!=nullptr)<<" binding="<<(binding!=nullptr)
               <<" animationPresent="<<(animation!=nullptr);
            if(animation)out<<" duration="<<animation->duration;
            out<<" "<<classification<<" snapshot={"<<ObserveBinding(clip,context)
               <<"}; activation snapshot only; no pose or file-content proof";
            Log(out.str());
        }catch(...){}
    }

    void ActivationObserver(RE::hkbClipGenerator* clip, const RE::hkbContext& context) {
        const auto original = previousActivate.load(std::memory_order_acquire);
        const auto pilot=BeginIdlePilot(clip,context);
        // Installed only after the previous function has been published.
        ObserveProbeOnActivation(context);
        auto sample = activationSamples.load(std::memory_order_relaxed);
        while (sample < kSampleLimit &&
               !activationSamples.compare_exchange_weak(sample, sample + 1, std::memory_order_relaxed)) {}
        if (sample >= kSampleLimit) {
            if(diagnosticLeaseReady.load(std::memory_order_acquire)){
                try{
                    ale::ClipSidecar::Identity id{};std::uint16_t index=0xffff;
                    if(CaptureClipIdentity(clip,context,1,id,index)){
                        std::scoped_lock lock(lifecycleMutex);
                        if(diagnosticLease&&lateTicketCount<48){
                            for(auto& t:lifecycleTickets)if(t.clip==id.clip)t={};
                            for(auto& t:lifecycleTickets)if(!t.serial){
                                t={id.clip,id.character,1000ULL+lateTicketCount++,diagnosticLease};
                                if(lateTicketCount>=48){diagnosticLeaseReady.store(false,std::memory_order_release);diagnosticLease.reset();}
                                break;
                            }
                        }
                    }
                }catch(...){}
            }
            if(donorEnabled)DonorActivate(original,clip,context);
            else original(clip, context);
            EndIdlePilot(pilot,clip,context);
            return;
        }
        std::string before;
        ale::ClipSidecar sidecar;
        ale::ClipSidecar::Identity key{};
        std::uint16_t native=0xffff;
        bool attached=false;
        try {
            AuditClipLifecycle();
            before = ObserveBinding(clip, context);
            if (CaptureClipIdentity(clip,context,static_cast<std::uint64_t>(sample)+1,key,native)) {
                // Test label, not an actual registered extended animation.
                attached=sidecar.attach(key,{65536u+native,native});
                const auto resolved=sidecar.resolve(key,native);
                auto other=key; ++other.scope;
                const bool ok=attached && resolved && resolved->extended==65536u+native &&
                    !sidecar.resolve(other,native) &&
                    !sidecar.resolve(key,static_cast<std::uint16_t>(native+1));
                if (attached) Log("Clip sidecar: scoped real activation "+std::string(ok?"PASS":"FAIL")+
                    " native="+std::to_string(native)+" extendedTestID="+std::to_string(65536u+native)+
                    " scope="+std::to_string(key.scope)+"; diagnostic only");
            }
        } catch (...) {}
        // Publish only a call-scoped numeric identity to this thread.
        // Never publish a binding pointer or change the reader descriptor.
        // No engine dereference is made through this scope after the call.
        if(attached&&previousDeactivate.load(std::memory_order_acquire)){
            std::scoped_lock lock(lifecycleMutex);
            // Supersede earlier activation for the same address. A ticket
            // is only evidence of a callback pair, not a lifetime guarantee.
            for(auto& t:lifecycleTickets)if(t.clip==key.clip)t={};
            for(auto& t:lifecycleTickets)if(!t.serial){
                t={key.clip,key.character,static_cast<std::uint64_t>(sample)+1};break;
            }
        }
        const ActivationScope scope{key,native,65536u+native};
        const auto* prior=activeScope;
        const auto hitsBefore=readerTelemetry?::InterlockedCompareExchange(&readerTelemetry->hits,0,0):0;
        if(attached){
            try {Log("HKX live stage 88: PASS real activation identity native="+
                std::to_string(native)+" scope="+std::to_string(key.scope));}catch(...){}
        }
        {
            ActivationScopeGuard guard(attached?&scope:nullptr);
            if(attached){
                const auto match=sidecar.resolve(scope.key,scope.source);
                try {Log("HKX live stage 89: "+std::string(activeScope==&scope&&match&&
                    match->extended==scope.testID?"PASS":"INCONCLUSIVE")+
                    " thread-local diagnostic ID only; no real replacement selection");}catch(...){}
            }
            if(donorEnabled)DonorActivate(original,clip,context);
            else original(clip, context);
        }
        EndIdlePilot(pilot,clip,context);
        const auto hitsAfter=readerTelemetry?::InterlockedCompareExchange(&readerTelemetry->hits,0,0):0;
        if(attached){
            try {Log("HKX live stage 97: OBSERVED global reader delta="+std::to_string(hitsAfter-hitsBefore)+
                " during activation; concurrent hits possible, no clip-specific proof");}catch(...){}
        }
        // Numeric snapshot of the live control while the original activation
        // caller still owns the clip. No reference acquisition or retention.
        if(attached){
            try{
                std::uintptr_t control=0,controlVT=0,binding=0,clipBinding=0;
                std::uint16_t flags=0,refs=0;
                const bool readable=ReadValue(key.clip+0x88,control)&&control&&
                    ReadValue(control,controlVT)&&ReadValue(control+8,flags)&&ReadValue(control+0xa,refs)&&
                    ReadValue(control+0x38,binding)&&ReadValue(key.clip+0xa0,clipBinding);
                const auto expected=reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr))+0xbd9230+0xdb1088;
                Log("HKX live stage 101: "+std::string(readable&&controlVT==expected?"OBSERVED":"SKIP")+
                    " native control flags="+std::to_string(flags)+" refs="+std::to_string(refs)+
                    " binding present="+std::to_string(bool(binding))+" clip binding present="+
                    std::to_string(bool(clipBinding))+"; observation only");
            }catch(...){}
        }
        if(attached){
            try{ObserveActiveMapping(key,native,clip,context);}
            catch(...){/* diagnostic must not interrupt native activation */}
        }
        sidecar.retire();
        if(attached){
            try {Log("HKX live stage 91: "+std::string(activeScope==prior&&!sidecar.resolve(key,native)?"PASS":"INCONCLUSIVE")+
                " activation-scope retirement only; not clip deactivation ownership");}catch(...){}
        }
        try {
            Log("Activate sample " + std::to_string(sample) + ": before={" + before +
                "} after={" + ObserveBinding(clip, context) + "}");
        } catch (...) {}
    }

    void InstallActivationObserver() {
        if (!nativeEnabled) return;
        const auto ini = fs::absolute("Data/SKSE/Plugins/AnimationLimitExtender.ini");
        if (::GetPrivateProfileIntW(L"Experimental", L"EnableActivationObserver", 1, ini.c_str()) != 1) {
            Log("Activation observer: disabled by configuration");
            return;
        }
        const REL::Relocation<std::uintptr_t> table{RE::VTABLE_hkbClipGenerator[0]};
        const auto cell = table.address() + 4 * sizeof(std::uintptr_t);
        std::uintptr_t previous = 0;
        if (!ReadValue(cell, previous) || !previous) { Log("Activation observer: unreadable vtable entry"); return; }
        if (previous == reinterpret_cast<std::uintptr_t>(&ActivationObserver)) return;
        MEMORY_BASIC_INFORMATION mbi{};
        if (!::VirtualQuery(reinterpret_cast<const void*>(previous), &mbi, sizeof(mbi)) ||
            mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) ||
            !(mbi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) {
            Log("Activation observer: previous entry not executable"); return;
        }
        const REL::Relocation<std::uintptr_t> native{REL::ID(59252)};
        const auto oar = ::GetModuleHandleW(L"OpenAnimationReplacer.dll");
        const bool isNative = previous == native.address();
        const bool isOAR = oar && mbi.Type == MEM_IMAGE && mbi.AllocationBase == reinterpret_cast<void*>(oar);
        // Animation Injector ClipHooks.cpp (aac46ebc): Activate::thunk has the
        // same signature and saves/calls the prior hkbClipGenerator vfunc 4.
        const auto injector = ::GetModuleHandleW(L"AnimationInjector.dll");
        const bool isInjector = injector && mbi.Type == MEM_IMAGE &&
            mbi.AllocationBase == reinterpret_cast<void*>(injector);
        if (!isNative && !isOAR && !isInjector) {
            std::ostringstream details;
            details << "Activation observer: unknown previous hook; skipped; entry=0x" << std::hex << previous
                    << " allocationBase=0x" << reinterpret_cast<std::uintptr_t>(mbi.AllocationBase)
                    << " regionType=0x" << mbi.Type << " protection=0x" << mbi.Protect;
            Log(details.str());
            wchar_t modulePath[32768]{};
            if (mbi.Type == MEM_IMAGE && ::GetModuleFileNameW(reinterpret_cast<HMODULE>(mbi.AllocationBase), modulePath, 32768))
                Log("Activation entry owner: " + fs::path(modulePath).filename().string());
            else Log("Activation entry owner: not identified as loaded image");
            std::array<unsigned char, 32> code{};
            if (ReadValue(previous, code)) {
                std::ostringstream bytes;
                bytes << "Activation entry bytes:";
                for (auto b : code) bytes << ' ' << std::hex << std::setfill('0') << std::setw(2) << static_cast<unsigned>(b);
                Log(bytes.str());
                std::uintptr_t destination = 0;
                if (code[0] == 0xe9) {
                    std::int32_t displacement{};
                    std::memcpy(&displacement, code.data()+1, sizeof(displacement));
                    destination = previous + 5 + static_cast<std::intptr_t>(displacement);
                } else if (code[0] == 0xff && code[1] == 0x25) {
                    std::int32_t displacement{};
                    std::memcpy(&displacement, code.data()+2, sizeof(displacement));
                    ReadValue(previous + 6 + static_cast<std::intptr_t>(displacement), destination);
                }
                if (destination) {
                    MEMORY_BASIC_INFORMATION dest{};
                    std::ostringstream target;
                    target << "Activation entry first jump target=0x" << std::hex << destination;
                    if (::VirtualQuery(reinterpret_cast<const void*>(destination), &dest, sizeof(dest))) {
                        target << " allocationBase=0x" << reinterpret_cast<std::uintptr_t>(dest.AllocationBase);
                        wchar_t owner[32768]{};
                        if (dest.Type == MEM_IMAGE && ::GetModuleFileNameW(reinterpret_cast<HMODULE>(dest.AllocationBase), owner, 32768))
                            target << " module=" << fs::path(owner).filename().string();
                    }
                    Log(target.str());
                }
            }
            return;
        }
        previousActivate.store(reinterpret_cast<ActivateFn>(previous), std::memory_order_release);
        DWORD protection = 0;
        auto* location = reinterpret_cast<void* volatile*>(cell);
        if (!::VirtualProtect(reinterpret_cast<void*>(cell), sizeof(void*), PAGE_READWRITE, &protection)) {
            Log("Activation observer: vtable protection change failed"); return;
        }
        auto* observed = ::InterlockedCompareExchangePointer(location,
            reinterpret_cast<void*>(&ActivationObserver), reinterpret_cast<void*>(previous));
        DWORD ignored = 0;
        const bool restored = ::VirtualProtect(reinterpret_cast<void*>(cell), sizeof(void*), protection, &ignored) != 0;
        if (observed != reinterpret_cast<void*>(previous)) {
            Log("Activation observer: entry changed during install; skipped");
        } else {
            Log(std::string("Activation observer: installed; chained to ") + (isInjector ? "AnimationInjector" : (isOAR ? "OAR" : "native")));
        }
        if (!restored) Log("Activation observer: WARNING page protection restore failed");
    }

    void VerifyActivationObserver() {
        if (!nativeEnabled || !previousActivate.load(std::memory_order_acquire)) return;
        const REL::Relocation<std::uintptr_t> table{RE::VTABLE_hkbClipGenerator[0]};
        std::uintptr_t current = 0;
        if (ReadValue(table.address() + 4 * sizeof(std::uintptr_t), current))
            Log(std::string("Activation observer top-level slot: ") +
                (current == reinterpret_cast<std::uintptr_t>(&ActivationObserver) ? "ALE" : "another entry") +
                "; samples reserved=" + std::to_string(activationSamples.load(std::memory_order_relaxed)));
    }

    // Runtime loader ABI from Animation Injector aac46ebc, not CommonLib v3.7
    // (whose slots 1 and 3 are still declared as unknown). Chain only the
    // known Injector entry; never call these functions on synthetic objects.
    using FileFn = std::int32_t (*)(RE::AnimationFileManagerSingleton*, const RE::hkbContext&,
        RE::hkbClipGenerator*, void*);
    std::atomic<FileFn> priorQueue{nullptr}, priorUnload{nullptr};
    std::atomic<unsigned> queueSamples{0}, unloadSamples{0};
    constexpr unsigned kLoaderSamples = 64;

    bool ReserveLoaderSample(std::atomic<unsigned>& counter, unsigned& n) noexcept {
        n = counter.load(std::memory_order_relaxed);
        while (n < kLoaderSamples) {
            if (counter.compare_exchange_weak(n, n+1, std::memory_order_relaxed)) return true;
        }
        return false;
    }

    std::string LoaderBindingSnapshot(std::uintptr_t character, std::uint16_t index, ale::BindingObservation* evidence = nullptr) {
        if (evidence) *evidence = {};
        std::uintptr_t set = 0, vt = 0, array = 0, slot = 0, binding = 0, animation = 0;
        std::int32_t count = 0;
        if (!character || index == 0xffff) return "unavailable";
        if (!ReadValue(character + 0x68, set) || !set) {
            std::uintptr_t setup = 0;
            if (!ReadValue(character + 0x50, setup) || !setup || !ReadValue(setup + 0x38, set) || !set)
                return "set unavailable";
        }
        const REL::Relocation<std::uintptr_t> expected{RE::hkbAnimationBindingSet::VTABLE[0]};
        if (!ReadValue(set, vt) || vt != expected.address()) return "set type mismatch";
        std::ostringstream out;
        out << "set=0x" << std::hex << set << std::dec;
        if (!ReadValue(set + 0x10, array) || !ReadValue(set + 0x18, count) ||
            count < 0 || count > 2000000 || !array || index >= count)
            return out.str() + " index outside binding array";
        out << " slots=" << count;
        if (!ReadValue(array + static_cast<std::uintptr_t>(index)*8, slot) || !slot)
            return out.str() + " slot unavailable";
        out << " wrapper=0x" << std::hex << slot;
        const REL::Relocation<std::uintptr_t> wrapperType{RE::VTABLE_hkbAnimationBindingWithTriggers[0]};
        if (!ReadValue(slot, vt) || vt != wrapperType.address()) return out.str() + " wrapper type mismatch";
        if (!ReadValue(slot + 0x10, binding)) return out.str() + " binding unreadable";
        if (evidence) { evidence->set = set; evidence->wrapper = slot; evidence->binding = binding; }
        if (!binding) { if (evidence) evidence->state = ale::Residency::absent; return out.str() + " binding absent"; }
        out << " binding=0x" << binding;
        const REL::Relocation<std::uintptr_t> bindingType{RE::VTABLE_hkaAnimationBinding[0]};
        if (!ReadValue(binding, vt) || vt != bindingType.address()) return out.str() + " binding type mismatch";
        if (!ReadValue(binding + 0x18, animation)) return out.str() + " animation unreadable";
        if (evidence) { evidence->animation = animation; evidence->state = animation ? ale::Residency::resident : ale::Residency::partial; }
        out << " animation=0x" << animation;
        return out.str();
    }

    // Read only existing, call-scoped control/binding data. No extra
    // activation, native method call, retained pointer or graph lock.
    void ObserveActiveMapping(const ale::ClipSidecar::Identity& key,std::uint16_t before,
        RE::hkbClipGenerator* clip,const RE::hkbContext& context){
        ale::ClipSidecar::Identity after{};
        std::uint16_t index=0xffff;
        if(!CaptureClipIdentity(clip,context,key.scope,after,index)||
           after.clip!=key.clip||after.character!=key.character||
           after.behavior!=key.behavior||after.set!=key.set)return;
        ale::BindingObservation slot{};
        LoaderBindingSnapshot(after.character,index,&slot);
        if(slot.state!=ale::Residency::resident||slot.set!=after.set)return;
        std::uintptr_t control=0,vt=0,controlBinding=0,clipBinding=0,mapper=0;
        if(!ReadValue(after.clip+0x88,control)||!control||!ReadValue(control,vt)||
           vt!=reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr))+0xbd9230+0xdb1088||
           !ReadValue(control+0x38,controlBinding)||!controlBinding||
           !ReadValue(after.clip+0xa0,clipBinding)||
           !ReadValue(after.clip+0x98,mapper))return;
        const REL::Relocation<std::uintptr_t> bindingVT{RE::VTABLE_hkaAnimationBinding[0]};
        const REL::Relocation<std::uintptr_t> splineVT{RE::VTABLE_hkaSplineCompressedAnimation[0]};
        struct NativeArray {std::uintptr_t data=0;std::uint32_t count=0,capacity=0;};
        static_assert(sizeof(NativeArray)==16);
        auto array=[&](std::uintptr_t address,NativeArray& a){
            return ReadValue(address,a)&&a.count<=4096&&
                (a.capacity&0x3fffffffu)>=a.count&&(!a.count||a.data);
        };
        auto readBinding=[&](std::uintptr_t address,ale::SplinePoseBinding& out,
            std::uintptr_t& animation){
            std::uintptr_t type=0,name=0;
            std::uint32_t tracks=0,floats=0;
            std::uint8_t blend=0;
            if(!ReadValue(address,type)||type!=bindingVT.address()||
               !ReadValue(address+0x10,name)||!name||
               !ReadSmallString(name&~std::uintptr_t{1},out.skeletonName)||
               !std::all_of(out.skeletonName.begin(),out.skeletonName.end(),
                   [](unsigned char c){return c>=32&&c<127;})||
               !ReadValue(address+0x18,animation)||!animation||
               !ReadValue(animation,type)||type!=splineVT.address()||
               !ReadValue(animation+0x18,tracks)||tracks>4096||
               !ReadValue(animation+0x1c,floats)||floats>4096||
               !ReadValue(address+0x40,blend))return false;
            out.transforms=tracks;out.floats=floats;out.blend=blend;
            auto copy=[&](std::uintptr_t field,std::vector<std::uint16_t>& map){
                NativeArray a;
                if(!array(field,a))return false;
                map.resize(a.count);
                SIZE_T copied=0;
                if(a.count&&(!::ReadProcessMemory(::GetCurrentProcess(),
                    reinterpret_cast<const void*>(a.data),map.data(),map.size()*sizeof(std::uint16_t),&copied)||
                    copied!=map.size()*sizeof(std::uint16_t)))return false;
                NativeArray confirm;
                return array(field,confirm)&&confirm.data==a.data&&
                    confirm.count==a.count&&confirm.capacity==a.capacity;
            };
            return copy(address+0x20,out.transformMap)&&copy(address+0x30,out.floatMap);
        };
        ale::ActiveMappingObservation observation;
        std::uintptr_t slotAnimation=0,controlAnimation=0;
        NativeArray transformWeights,floatWeights;
        if(!readBinding(slot.binding,observation.slot,slotAnimation)||
           !readBinding(controlBinding,observation.control,controlAnimation)||
           !array(control+0x18,transformWeights)||!array(control+0x28,floatWeights)){
            Log("HKX live stage 185: SKIP active control binding/array shape unavailable scope="+
                std::to_string(key.scope));return;
        }
        // Recheck the call's clip, slot and control links after the copy.
        ale::BindingObservation again{};
        LoaderBindingSnapshot(after.character,index,&again);
        ale::ClipSidecar::Identity finalKey{};
        std::uint16_t finalIndex=0xffff;
        std::uintptr_t c2=0,b2=0,cb2=0,m2=0,a2=0,vt2=0;
        observation.stableIdentity=CaptureClipIdentity(clip,context,key.scope,finalKey,finalIndex)&&
            finalIndex==index&&finalKey.clip==after.clip&&finalKey.character==after.character&&
            finalKey.behavior==after.behavior&&finalKey.set==after.set&&
            again.state==ale::Residency::resident&&again.set==slot.set&&again.wrapper==slot.wrapper&&
            again.binding==slot.binding&&again.animation==slotAnimation&&slot.animation==slotAnimation&&
            ReadValue(after.clip+0x88,c2)&&c2==control&&ReadValue(control,vt2)&&vt2==vt&&
            ReadValue(control+0x38,b2)&&b2==controlBinding&&
            ReadValue(after.clip+0xa0,cb2)&&cb2==clipBinding&&
            ReadValue(after.clip+0x98,m2)&&m2==mapper&&
            ReadValue(controlBinding+0x18,a2)&&a2==controlAnimation;
        observation.clipUsesControlBinding=clipBinding==controlBinding;
        observation.sameSlotBinding=slot.binding==controlBinding;
        observation.sameAnimation=slotAnimation==controlAnimation;
        observation.mapperPresent=mapper!=0;
        observation.transformWeights=transformWeights.count;
        observation.floatWeights=floatWeights.count;
        // Same-call clock snapshots only, not a Generate invocation.
        auto clock=[&](ale::ClipClockFields& x){
            return ReadValue(controlAnimation+0x14,x.duration)&&
                ReadValue(after.clip+0xf0,x.localTime)&&ReadValue(after.clip+0xf4,x.time)&&
                ReadValue(control+0x10,x.controlTime)&&ReadValue(after.clip+0x58,x.cropStart)&&
                ReadValue(after.clip+0x5c,x.cropEnd)&&ReadValue(after.clip+0x60,x.startTime)&&
                ReadValue(after.clip+0x64,x.speed)&&ReadValue(after.clip+0x68,x.enforcedDuration)&&
                ReadValue(after.clip+0x72,x.mode)&&ReadValue(after.clip+0x73,x.flags)&&
                ReadValue(after.clip+0xfc,x.bufferSize)&&ReadValue(after.clip+0x100,x.echoBufferSize);
        };
        ale::ClipClockFields cFirst{},cSecond{};
        std::uintptr_t cNow=0,bNow=0,aNow=0;
        const bool clockStable=observation.stableIdentity&&clock(cFirst)&&clock(cSecond)&&
            ReadValue(after.clip+0x88,cNow)&&cNow==control&&
            ReadValue(control+0x38,bNow)&&bNow==controlBinding&&
            ReadValue(controlBinding+0x18,aNow)&&aNow==controlAnimation;
        const auto clockEvidence=ale::InspectClipClock(cFirst,cSecond,clockStable);
        const auto exactClock=[](float value){
            std::ostringstream out;
            out<<std::setprecision(std::numeric_limits<float>::max_digits10)<<value;
            return out.str();
        };
        Log("HKX live stage 195: "+std::string(clockEvidence.status==ale::ClipClockStatus::Observed?"OBSERVED":"INCONCLUSIVE")+
            " scope="+std::to_string(key.scope)+" clockStatus="+std::to_string(static_cast<unsigned>(clockEvidence.status))+
            " duration="+exactClock(cFirst.duration)+" clipLocalTime="+exactClock(cFirst.localTime)+
            " clipTime="+exactClock(cFirst.time)+" controlTime="+exactClock(cFirst.controlTime)+
            " cropStart="+exactClock(cFirst.cropStart)+" cropEnd="+exactClock(cFirst.cropEnd)+
            " startTime="+exactClock(cFirst.startTime)+" speed="+exactClock(cFirst.speed)+
            " enforcedDuration="+exactClock(cFirst.enforcedDuration)+" mode="+std::to_string(cFirst.mode)+
            " flags="+std::to_string(cFirst.flags)+" bufferSize="+std::to_string(cFirst.bufferSize)+
            " echoBufferSize="+std::to_string(cFirst.echoBufferSize)+
            " controlInDuration="+std::to_string(clockEvidence.controlInDuration)+
            "; activation clocks only, no evaluated output or sample-time proof");
        const auto details=ale::DescribeActiveMapping(observation);
        const auto status=details.status;
        // The control's weight arrays were bounded above. Copy twice
        // and recheck their headers and the control's binding links.
        auto weights=[&](std::uintptr_t field,const NativeArray& a,std::size_t expected){
            std::vector<std::uint8_t> first(a.count),second(a.count);
            auto copy=[&](auto& values){
                SIZE_T got=0;
                return !a.count||(a.data&&::ReadProcessMemory(::GetCurrentProcess(),
                    reinterpret_cast<const void*>(a.data),values.data(),values.size(),&got)&&got==values.size());
            };
            NativeArray check;
            std::uintptr_t controlNow=0,bindingNow=0;
            const bool stable=observation.stableIdentity&&copy(first)&&copy(second)&&first==second&&
                array(field,check)&&check.data==a.data&&check.count==a.count&&check.capacity==a.capacity&&
                ReadValue(after.clip+0x88,controlNow)&&controlNow==control&&
                ReadValue(control+0x38,bindingNow)&&bindingNow==controlBinding;
            return ale::InspectControlWeights(first,expected,stable);
        };
        const auto tw=weights(control+0x18,transformWeights,observation.control.transforms);
        const auto fw=weights(control+0x28,floatWeights,observation.control.floats);
        Log("HKX live stage 191: OBSERVED scope="+std::to_string(key.scope)+
            " blend="+ale::BlendEvidenceName(ale::DescribeBlend(observation.control.blend))+
            " transformWeightCopy="+std::to_string(tw.valid)+
            " transformZero="+std::to_string(tw.zero)+
            " transformPartial="+std::to_string(tw.partial)+
            " transformFull="+std::to_string(tw.full)+
            " floatWeightCopy="+std::to_string(fw.valid)+
            " floatZero="+std::to_string(fw.zero)+
            " floatPartial="+std::to_string(fw.partial)+
            " floatFull="+std::to_string(fw.full)+
            "; per-control bytes only, no isolated blending proof");
        Log("HKX live stage 185: OBSERVED scope="+std::to_string(key.scope)+
            " indexBefore="+std::to_string(before)+" indexAfter="+std::to_string(index)+
            " evidence="+ale::ActiveMappingName(status)+
            " stableIdentity="+std::to_string(observation.stableIdentity)+
            " clipControlBinding="+std::to_string(observation.clipUsesControlBinding)+
            " slotControlBinding="+std::to_string(observation.sameSlotBinding)+
            " sameAnimation="+std::to_string(observation.sameAnimation)+
            " mapperPresent="+std::to_string(observation.mapperPresent)+
            " slotTracks="+std::to_string(observation.slot.transforms)+
            " controlTracks="+std::to_string(observation.control.transforms)+
            " slotTransformMap="+std::to_string(observation.slot.transformMap.size())+
            " controlTransformMap="+std::to_string(observation.control.transformMap.size())+
            " slotFloatMap="+std::to_string(observation.slot.floatMap.size())+
            " controlFloatMap="+std::to_string(observation.control.floatMap.size())+
            " transformWeights="+std::to_string(observation.transformWeights)+
            " floatWeights="+std::to_string(observation.floatWeights)+
            " slotBlend="+std::to_string(observation.slot.blend)+
            " controlBlend="+std::to_string(observation.control.blend)+
            " slotIssue="+ale::MappingMetadataIssueName(details.slotIssue)+
            " controlIssue="+ale::MappingMetadataIssueName(details.controlIssue)+
            " transformWeightMismatch="+std::to_string(details.transformWeightMismatch)+
            " floatWeightMismatch="+std::to_string(details.floatWeightMismatch)+
            "; call-scoped metadata only, no effective bone order proven");
        if(observation.stableIdentity){
            auto list=[](const std::vector<std::uint16_t>& map){
                std::string s;
                for(std::size_t i=0;i<map.size()&&i<256;++i)
                    s+=(i?",":"")+std::to_string(map[i]);
                if(map.size()>256)s+=",truncated";
                return s;
            };
            Log("HKX live stage 186: OBSERVED scope="+std::to_string(key.scope)+
                " skeleton="+observation.control.skeletonName+
                " slotMap=["+list(observation.slot.transformMap)+
                "] controlMap=["+list(observation.control.transformMap)+
                "] slotFloats=["+list(observation.slot.floatMap)+
                "] controlFloats=["+list(observation.control.floatMap)+
                "]; metadata, no graph publication");
        }
    }

    // Isolated x64 experiment, not a patch to Skyrim. Windows x64 ABI:
    // RCX = pointer array, EDX = uint32 index, R8D = count.
    // Both functions bounds-check the effective index and return zero if invalid.
    // Only difference: movzx edx,dx vs mov edx,edx + nop.
    // Native activation at +175 similarly narrows its index before array lookup.
    // Never pass a live Havok array or call through the returned pointer.
    using LookupSliceFn=std::uintptr_t (*)(const std::uintptr_t*,std::uint32_t,std::uint32_t);
    struct LookupSliceMemory {
        void* ptr=nullptr;
        ~LookupSliceMemory() { if (ptr) ::VirtualFree(ptr,0,MEM_RELEASE); }
    };
    bool RunLookupSlice(const std::uintptr_t* array,std::uint32_t count,
        bool widened,std::array<std::uintptr_t,6>& results) {
        // movzx edx,dx ; cmp edx,r8d ; jae invalid ;
        // mov rax,[rcx+rdx*8] ; ret ; invalid: xor eax,eax ; ret
        std::array<unsigned char,16> code{
            0x0f,0xb7,0xd2, 0x44,0x39,0xc2, 0x73,0x05,
            0x48,0x8b,0x04,0xd1, 0xc3, 0x31,0xc0,0xc3
        };
        if (widened) { code[0]=0x89; code[1]=0xd2; code[2]=0x90; }
        LookupSliceMemory memory;
        memory.ptr=::VirtualAlloc(nullptr,code.size(),MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
        if (!memory.ptr) return false;
        std::memcpy(memory.ptr,code.data(),code.size());
        DWORD old=0;
        if (!::VirtualProtect(memory.ptr,code.size(),PAGE_EXECUTE_READ,&old) ||
            !::FlushInstructionCache(::GetCurrentProcess(),memory.ptr,code.size())) return false;
        const auto fn=reinterpret_cast<LookupSliceFn>(memory.ptr);
        constexpr std::uint32_t indices[]{0,65533,65535,65536,65537,131072};
        for (std::size_t i=0;i<results.size();++i) results[i]=fn(array,indices[i],count);
        return true;
    }
    bool isolatedLookupDone=false;
    void ProbeIsolatedLookup(const ale::BindingObservation& low,
        const ale::BindingObservation& high) {
        if (isolatedLookupDone) return;
        isolatedLookupDone=true;
        // Recheck full native instruction block rather than trust partial anchors.
        // This is an eligibility check only; no executable Skyrim memory is changed.
        constexpr std::array<unsigned char,29> expected{
            0x0f,0xb7,0x4b,0x70,0x4c,0x89,0xac,0x24,0x20,0x01,0x00,0x00,
            0x3b,0x4a,0x18,0x7d,0x17,0x48,0x8b,0x42,0x10,
            0x48,0x0f,0xb7,0xc9,0x4c,0x8b,0x2c,0xc8
        };
        const REL::Relocation<std::uintptr_t> activate{REL::ID(59252)};
        std::array<unsigned char,expected.size()> actual{};
        SIZE_T n=0;
        if (!::ReadProcessMemory(::GetCurrentProcess(),
            reinterpret_cast<const void*>(activate.address()+0x160),actual.data(),actual.size(),&n) ||
            n!=actual.size() || (actual!=expected && !VerifyNativeReader())) {
            Log("Sidecar isolated lookup: native reference block changed; skipped");
            return;
        }
        // Check process dynamic-code policy before allocating executable memory.
        // Older SDK target macros can hide the declaration even when the
        // running OS exports it. Resolve dynamically with the exact Win32 ABI.
        using MitigationPolicyFn=BOOL (WINAPI *)(HANDLE,PROCESS_MITIGATION_POLICY,PVOID,SIZE_T);
        const auto kernel=::GetModuleHandleW(L"kernel32.dll");
        const auto getPolicy=kernel?reinterpret_cast<MitigationPolicyFn>(
            ::GetProcAddress(kernel,"GetProcessMitigationPolicy")):nullptr;
        PROCESS_MITIGATION_DYNAMIC_CODE_POLICY policy{};
        if (!getPolicy || !getPolicy(::GetCurrentProcess(),ProcessDynamicCodePolicy,&policy,sizeof(policy)) ||
            policy.ProhibitDynamicCode) {
            Log("Sidecar isolated lookup: dynamic code policy unavailable/prohibited; skipped");
            return;
        }
        // Private array of numeric observations. Nothing is dereferenced.
        // Distinct nonzero markers at 65533, 65535 and 65537 test boundaries.
        constexpr std::uint32_t count=65538;
        std::vector<std::uintptr_t> slots(count,0);
        slots[0]=low.wrapper; slots[65533]=1; slots[65535]=2;
        slots[65536]=high.wrapper; slots[65537]=3;
        std::array<std::uintptr_t,6> narrow{},wide{};
        if (!RunLookupSlice(slots.data(),count,false,narrow) ||
            !RunLookupSlice(slots.data(),count,true,wide)) {
            Log("Sidecar isolated lookup: executable slice allocation failed; skipped");
            return;
        }
        const bool ok=narrow==std::array<std::uintptr_t,6>{low.wrapper,1,2,low.wrapper,0,low.wrapper} &&
            wide==std::array<std::uintptr_t,6>{low.wrapper,1,2,high.wrapper,3,0};
        Log("Sidecar isolated lookup: "+std::string(ok?"PASS":"FAIL")+
            " native reference block verified; 65536 narrow aliases 0, widened retains 65536; "
            "65537 and out-of-range 131072 checked; private RX code and private array only");
    }

    // Run the shared native detour core using only a private two-slot array.
    // The live detour remains unarmed; the private executable copy uses its
    // own immutable descriptor. Test uses resident wrapper as numeric value.
    // Windows ABI harness saves nonvolatile R13 and maps arguments to RAX/ECX.
    bool ProbeSharedResolver(const ale::BindingObservation& low,
        const ale::BindingObservation& high, std::uint32_t testID=65536) {
        if (!VerifyNativeReader() || !readerTelemetry ||
            ::InterlockedCompareExchange(&readerTelemetry->hits,0,0)<=0) {
            Log("Sidecar resolver batch: SKIP live detour not verified/executed"); return false;
        }
        using PolicyFn=BOOL (WINAPI *)(HANDLE,PROCESS_MITIGATION_POLICY,PVOID,SIZE_T);
        const auto kernel=::GetModuleHandleW(L"kernel32.dll");
        const auto getPolicy=kernel?reinterpret_cast<PolicyFn>(
            ::GetProcAddress(kernel,"GetProcessMitigationPolicy")):nullptr;
        PROCESS_MITIGATION_DYNAMIC_CODE_POLICY policy{};
        if (!getPolicy || !getPolicy(::GetCurrentProcess(),ProcessDynamicCodePolicy,&policy,sizeof(policy)) ||
            policy.ProhibitDynamicCode) {
            Log("Sidecar resolver batch: SKIP dynamic code policy"); return false;
        }
        // Use writable SKSE trampoline for live telemetry, but private
        // experiment needs RW data while executing RX code. Two pages.
        // Instead use a separate temporary RWX-free test with the telemetry
        // stores replaced by NOPs: exact resolver core remains unchanged.
        LookupSliceMemory memory;
        memory.ptr=::VirtualAlloc(nullptr,256,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
        if (!memory.ptr) { Log("Sidecar resolver batch: SKIP allocation"); return false; }
        auto* base=static_cast<unsigned char*>(memory.ptr);
        const auto address=reinterpret_cast<std::uintptr_t>(base);
        // entry +128: push r13; mov rax,rcx; mov ecx,edx; jmp rel32 to core.
        // exit +144: mov rax,r13; pop r13; ret.
        const unsigned char entry[]{0x41,0x55,0x48,0x89,0xc8,0x89,0xd1,0xe9,0x74,0xff,0xff,0xff};
        const unsigned char exit[]{0x4c,0x89,0xe8,0x41,0x5d,0xc3};
        std::array<std::uintptr_t,2> slots{low.wrapper,low.wrapper};
        std::array<std::uintptr_t,2> other{low.wrapper,low.wrapper};
        auto run=[&](std::uint32_t extendedID,std::uintptr_t expectedArray,
            const std::uintptr_t* input,std::uint32_t index,std::uintptr_t expected) {
            auto code=BuildReaderCode(address+144);
            std::memcpy(code.data()+27,&testID,4);
            std::fill(code.begin()+42,code.begin()+55,0x90);
            const std::uint32_t nativeIndex=1;
            std::memcpy(code.data()+88,&expectedArray,8);
            std::memcpy(code.data()+96,&nativeIndex,4);
            std::memcpy(code.data()+100,&extendedID,4);
            std::memcpy(code.data()+104,&high.wrapper,8);
            std::memcpy(base,code.data(),code.size());
            std::memcpy(base+128,entry,sizeof(entry));
            std::memcpy(base+144,exit,sizeof(exit));
            DWORD old=0;
            if (!::VirtualProtect(base,256,PAGE_EXECUTE_READ,&old) ||
                !::FlushInstructionCache(::GetCurrentProcess(),base,256)) return false;
            using Fn=std::uintptr_t(*)(const std::uintptr_t*,std::uint32_t);
            const auto value=reinterpret_cast<Fn>(base+128)(input,index);
            DWORD ignored=0;
            if (!::VirtualProtect(base,256,PAGE_READWRITE,&ignored)) return false;
            return value==expected;
        };
        const auto key=reinterpret_cast<std::uintptr_t>(slots.data());
        const bool resolved=run(testID,key,slots.data(),1,high.wrapper);
        Log("Sidecar resolver stage 4: "+std::string(resolved?"PASS":"FAIL")+
            " shared executable resolver ID="+std::to_string(testID)+" -> wrapper address; private array");
        if (!resolved) return false;
        const bool fallback=run(testID,key,other.data(),1,low.wrapper) &&
            run(testID,key,slots.data(),0,low.wrapper) &&
            run(testID+1,key,slots.data(),1,low.wrapper);
        Log("Sidecar resolver stage 5: "+std::string(fallback?"PASS":"FAIL")+
            " wrong array/index/extended ID returns native wrapper; private array");
        return fallback;
    }

    bool extendedShadowTestDone=false;
    void ProbeExtendedShadow(std::uintptr_t character, std::uint16_t source,
        const ale::BindingObservation& high) {
        if (extendedShadowTestDone || high.state!=ale::Residency::resident ||
            !high.set || !high.wrapper || !high.binding || !high.animation || source==0) return;
        ale::BindingObservation low{};
        LoaderBindingSnapshot(character,0,&low);
        if (low.set!=high.set || !low.wrapper || low.wrapper==high.wrapper ||
            (low.state!=ale::Residency::resident && low.state!=ale::Residency::absent)) {
            Log("Sidecar shadow: low-index observation unavailable; deferred");
            return;
        }
        // Stage 3 only when the live reader has actually executed and still matches.
        if (VerifyNativeReader() && readerTelemetry && ::InterlockedCompareExchange(&readerTelemetry->hits,0,0)>0) {
            Log("Sidecar batch stage 3: running isolated widened lookup");
            ProbeIsolatedLookup(low,high);
            ProbeSharedResolver(low,high);
        } else Log("Sidecar batch stage 3: SKIP native reader not verified/executed");
        using Table=ale::ExtendedIndexTable;
        Table table(200000);
        const Table::Entry lo{low.wrapper,low.binding,low.animation};
        const Table::Entry hi{high.wrapper,high.binding,high.animation};
        const bool valid=table.put(0,lo) && table.put(65536,hi) &&
            table.put(199999,hi) && table.lookup(0)==lo &&
            table.lookup(65536)==hi && table.lookup(199999)==hi &&
            !table.lookup(65535) && !table.lookup(200000) &&
            !Table::nativeIndex(65536) && !Table::nativeIndex(65534);
        extendedShadowTestDone=true;
        Log("Sidecar shadow: 32-bit lookup test "+std::string(valid?"PASS":"FAIL")+
            " extendedID=65536 sourceNativeIndex="+std::to_string(source)+
            " distinct from index 0; boundary=199999; NO native extended lookup or playback");
    }

    template<bool Queue>
    std::int32_t ObserveFile(RE::AnimationFileManagerSingleton* self, const RE::hkbContext& ctx,
        RE::hkbClipGenerator* clip, void* sync) {
        auto& previous = Queue ? priorQueue : priorUnload;
        auto& counter = Queue ? queueSamples : unloadSamples;
        const auto original = previous.load(std::memory_order_acquire);
        unsigned sample = 0;
        if (!ReserveLoaderSample(counter, sample)) return original(self, ctx, clip, sync);
        // OAR passes truncated synthetic context/clip objects. Read only the
        // first character pointer and scalar fields known present in its dummy.
        // Never read a vtable or animationControl from an arbitrary loader clip.
        std::uintptr_t character = 0;
        std::uint16_t before = 0xffff, after = 0xffff;
        std::uint64_t userBefore = 0, userAfter = 0;
        const auto address = reinterpret_cast<std::uintptr_t>(clip);
        const bool hasCharacter = ReadValue(reinterpret_cast<std::uintptr_t>(&ctx), character);
        const bool readBefore = clip && ReadValue(address + 0x70, before) && ReadValue(address + 0x30, userBefore);
        ale::BindingObservation releaseBefore{}, releaseAfter{};
        std::string releaseBeforeText, releaseAfterText;
        if constexpr (!Queue) {
            if (!sync && hasCharacter && readBefore) {
                try { releaseBeforeText = LoaderBindingSnapshot(character, before, &releaseBefore); } catch (...) {}
            }
        }
        const auto result = original(self, ctx, clip, sync);
        // Never read the clip or context after Unload. A bounded ReadProcessMemory
        // snapshot of the previously observed character is best effort only;
        // address reuse/races remain possible, so this never authorizes reuse.
        if constexpr (!Queue) {
            if (releaseBefore.set && releaseBefore.wrapper) {
                try { releaseAfterText = LoaderBindingSnapshot(character, before, &releaseAfter); } catch (...) {}
            }
        }
        // Do not touch the clip after an Unload: it may be retired by the chain.
        bool readAfter = false;
        if constexpr (Queue) {
            readAfter = clip && ReadValue(address + 0x70, after) && ReadValue(address + 0x30, userAfter);
        }
        try {
            std::ostringstream line;
            line << "Native loader " << (Queue ? "Queue" : "Unload") << " sample " << sample
                 << " result=" << result << " sync=" << (sync != nullptr);
            if (hasCharacter) line << " character=0x" << std::hex << character << " clip=0x" << address << std::dec;
            if (readBefore) line << " indexBefore=" << before << " userDataBefore=" << (userBefore != 0);
            if (readAfter) line << " indexAfter=" << after << " userDataAfter=" << (userAfter != 0);
            if constexpr (!Queue) {
                line << " before={" << releaseBeforeText << "} after={" << releaseAfterText << "}"
                     << " transition=" << ale::describe(ale::compare(releaseBefore, releaseAfter))
                     << " reuseAuthorized=no";
            }
            Log(line.str());
        } catch (...) {}
        return result;
    }

    // Load returns bool, unlike Queue/Unload (int32_t). Preserve the ABI.
    using LoadFn = bool (*)(RE::AnimationFileManagerSingleton*, const RE::hkbContext&,
        RE::hkbClipGenerator*, void*);
    std::atomic<LoadFn> priorLoad{nullptr};
    std::atomic<unsigned> loadSamples{0};

    // Numeric identities are observations only, never retained as owning pointers.
    // Bounds and vtables checked before following any nested binding field.
    bool ObserveLoad(RE::AnimationFileManagerSingleton* self, const RE::hkbContext& ctx,
        RE::hkbClipGenerator* clip, void* sync) {
        const auto original = priorLoad.load(std::memory_order_acquire);
        unsigned sample = 0;
        if (!ReserveLoaderSample(loadSamples, sample)) return original(self, ctx, clip, sync);
        std::uintptr_t character = 0;
        std::uint16_t index = 0xffff;
        const auto address = reinterpret_cast<std::uintptr_t>(clip);
        const bool readable = ReadValue(reinterpret_cast<std::uintptr_t>(&ctx), character) &&
            clip && ReadValue(address + 0x70, index);
        std::string before;
        try { if (readable) before = LoaderBindingSnapshot(character, index); } catch (...) {}
        const bool result = original(self, ctx, clip, sync);
        try {
            // Re-read only the scalar fields available even on OAR dummy clips.
            std::uintptr_t afterCharacter = 0;
            std::uint16_t afterIndex = 0xffff;
            const bool afterReadable = ReadValue(reinterpret_cast<std::uintptr_t>(&ctx), afterCharacter) &&
                clip && ReadValue(address + 0x70, afterIndex);
            std::ostringstream line;
            line << "Native loader Load sample " << sample << " result=" << result
                 << " sync=" << (sync != nullptr) << " character=0x" << std::hex << character
                 << " clip=0x" << address << std::dec << " indexBefore=" << index
                 << " before={" << before << "} indexAfter=" << afterIndex << " after={";
            if (afterReadable && afterCharacter == character) line << LoaderBindingSnapshot(afterCharacter, afterIndex);
            else line << "unavailable or changed character";
            line << "}";
            Log(line.str());
        } catch (...) {}
        return result;
    }

    static_assert(std::is_same_v<decltype(&ObserveLoad), LoadFn>);
    static_assert(std::is_same_v<decltype(&ObserveFile<true>), FileFn>);
    static_assert(std::is_same_v<decltype(&ObserveFile<false>), FileFn>);

    // Explicit one-shot OAR-style preload experiment. Persistent storage
    // intentionally retained until process exit, never used for activation.
    struct alignas(16) QueueProbeStorage {
        std::byte pad00[0x30]{};
        std::uint64_t userData=0;
        std::byte pad38[0x38]{};
        std::uint16_t index=0xffff;
        std::byte tail[0x110-0x72]{};
    };
    static_assert(offsetof(QueueProbeStorage,userData)==0x30);
    static_assert(offsetof(QueueProbeStorage,index)==0x70);
    static_assert(sizeof(QueueProbeStorage)==0x110);
    QueueProbeStorage probeStorageBank[4]{};
    QueueProbeStorage& CurrentProbeStorage() { return probeStorageBank[2*activeLiveProbe+(liveReload?1:0)]; }
    std::uintptr_t probeSet=0,probeWrapper=0,probeCharacter=0;
    std::atomic<bool> probeWatching{false};
    bool probePending=false;
    unsigned probePolls=0;
    using ProbeClock=std::chrono::steady_clock;
    ProbeClock::time_point probeDeadline{};
    ale::LiveReadinessWindow<ProbeClock> liveReadiness;
    std::atomic<bool> probeRetryActive{false}, probeTaskQueued{false};
    std::atomic<std::uint64_t> nextProbeTick{0};
    std::uintptr_t probeLoaderAddress=0;
    bool probeOwnReference=false;
    bool probeReleased=false;
    struct alignas(16) QueueContextStorage {
        RE::hkbCharacter* character=nullptr;
        std::byte tail[sizeof(RE::hkbContext)-sizeof(RE::hkbCharacter*)]{};
    };
    static_assert(sizeof(QueueContextStorage)==sizeof(RE::hkbContext));
    static_assert(offsetof(QueueContextStorage,character)==0);
    QueueContextStorage probeContextBank[4]{};
    QueueProbeStorage leaseStorageBank[2]{};
    QueueContextStorage leaseContextBank[2]{};
    QueueContextStorage& CurrentProbeContext() { return probeContextBank[2*activeLiveProbe+(liveReload?1:0)]; }
    #include "IdleDonor.inl"

    void StopProbeRetry() {
        probeRetryActive.store(false,std::memory_order_release);
        probeWatching.store(false,std::memory_order_release);
        probePending=false;
        if (livePhase==LivePhase::running) livePhase=LivePhase::failed;
    }
    // Release only the request submitted by this persistent dummy. A shared
    // native slot is never detached, overwritten, or marked reusable by ALE.
    // Scoped strong-reference registry. Only the binding is owned: the
    // native wrapper, array and graph remain borrowed and are NOT published.
    // This runs before releasing our existing loader request under graph lock.
    void ProbeBindingOwnership(const ale::BindingObservation& observed) {
        if (!VerifyNativeReader() || !readerTelemetry ||
            ::InterlockedCompareExchange(&readerTelemetry->hits,0,0)<=0) {
            Log("Sidecar ownership stage 6: SKIP native lookup not verified"); return;
        }
        ale::BindingObservation current{};
        LoaderBindingSnapshot(probeCharacter,CurrentProbeStorage().index,&current);
        if (current.state!=ale::Residency::resident || current.set!=observed.set ||
            current.wrapper!=observed.wrapper || current.binding!=observed.binding ||
            current.animation!=observed.animation || !current.binding || !current.animation) {
            Log("Sidecar ownership stage 6: SKIP resident identity changed"); return;
        }
        auto* binding=reinterpret_cast<RE::hkaAnimationBinding*>(current.binding);
        std::uint16_t flags=0;
        std::int16_t baseline=0, acquired=0, released=0;
        const bool flagsRead=ReadValue(current.binding+8,flags);
        const bool countRead=ReadValue(current.binding+0xa,baseline);
        Log("Sidecar ownership header: flags="+std::to_string(flags)+" readable="+std::to_string(flagsRead)+
            " allocatedSize="+std::to_string(flags&0x7fff)+" refCount="+std::to_string(baseline)+
            " readable="+std::to_string(countRead));
        if (!flagsRead || !(flags&0x7fff) || !countRead || baseline<=0 || baseline>=32760) {
            Log("Sidecar ownership stage 6: SKIP reference header not eligible"); return;
        }
        // No additional allocation after attaching, except the registry
        // insertion itself, which is exception safe through hkRefPtr RAII.
        // The original loader request stays owned until this function exits.
        bool owns=false, indexed=false, detached=false;
        {
            RE::hkRefPtr<RE::hkaAnimationBinding> hold(binding);
            owns=hold.get()==binding && ReadValue(current.binding+0xa,acquired) &&
                static_cast<int>(acquired)==static_cast<int>(baseline)+1;
            if (owns) {
                std::map<std::uint32_t,RE::hkRefPtr<RE::hkaAnimationBinding>> registry;
                const auto [it,inserted]=registry.try_emplace(65536u,std::move(hold));
                const auto found=registry.find(65536u);
                std::uintptr_t animation=0;
                std::int16_t during=0;
                indexed=inserted && !hold && found!=registry.end() &&
                    found->second.get()==binding && registry.find(0)==registry.end() &&
                    registry.find(65535)==registry.end() &&
                    ReadValue(current.binding+0x18,animation) && animation==current.animation &&
                    ReadValue(current.binding+0xa,during) && during==acquired;
                registry.clear();
                detached=registry.empty() && !hold;
            }
        }
        // The loader request is still held here, so the object should remain
        // valid. Revalidate the live array before reading the reference count.
        ale::BindingObservation after{};
        LoaderBindingSnapshot(probeCharacter,CurrentProbeStorage().index,&after);
        const bool same=after.state==ale::Residency::resident && after.set==current.set &&
            after.wrapper==current.wrapper && after.binding==current.binding &&
            after.animation==current.animation;
        const bool balanced=same && ReadValue(current.binding+0xa,released) && released==baseline;
        Log("Sidecar ownership stage 6: "+std::string(owns?"PASS":"INCONCLUSIVE")+
            " Havok hkRefPtr reference count "+std::to_string(baseline)+"->"+std::to_string(acquired));
        Log("Sidecar ownership stage 7: "+std::string(!owns?"SKIP":indexed?"PASS":"FAIL")+
            " scoped owning registry ID=65536; move transfers reference; native array unchanged");
        Log("Sidecar ownership stage 8: "+std::string(owns&&indexed&&detached&&balanced?"PASS":"INCONCLUSIVE")+
            " registry release count="+std::to_string(released)+" baseline="+std::to_string(baseline)+
            "; loader request still held; no ownership retained across native Unload");
    }

    // A native loader lease, not a direct reference to packfile objects.
    // Keep a second persistent dummy alive during release of the first.
    // No asset bundle pointer guessed, no new native slot, no graph mutation.
    void ReportBundleHeader(const ale::BindingObservation& binding) {
        std::uintptr_t array=0;
        std::int32_t size=0;
        std::uint32_t capacityFlags=0;
        const bool readable=ReadValue(binding.set+0x20,array) &&
            ReadValue(binding.set+0x28,size) && ReadValue(binding.set+0x2c,capacityFlags);
        const auto capacity=capacityFlags&0x3fffffffu;
        const bool plausible=readable && size>=0 && size<=1000000 &&
            static_cast<std::uint32_t>(size)<=capacity && (!size || array);
        Log("Sidecar asset bundle header: "+std::string(plausible?"plausible":"unavailable/unknown")+
            " size="+std::to_string(size)+" capacity="+std::to_string(capacity)+
            "; no bundle-to-binding association proven; no bundle dereference");
    }
    bool AcquireSecondLease(RE::AnimationFileManagerSingleton* loader,std::uintptr_t table,
        const ale::BindingObservation& before) {
        if (liveReload || activeLiveProbe>=2 || !VerifyNativeReader()) return false;
        auto& storage=leaseStorageBank[activeLiveProbe];
        auto& context=leaseContextBank[activeLiveProbe];
        if (storage.index!=0xffff || storage.userData!=0) return false;
        std::uintptr_t queue=0;
        if (!ReadValue(table+8,queue) ||
            !ExecutableInModule(queue,::GetModuleHandleW(L"AnimationInjector.dll"))) {
            Log("Sidecar lease stage 9: SKIP queue owner unknown"); return false;
        }
        // All allocations and log construction occur outside the native
        // request interval where possible. Persistent storage never reused.
        storage.index=CurrentProbeStorage().index;
        context.character=CurrentProbeContext().character;
        const auto result=reinterpret_cast<FileFn>(queue)(loader,
            *reinterpret_cast<const RE::hkbContext*>(&context),
            reinterpret_cast<RE::hkbClipGenerator*>(&storage),nullptr);
        const bool acquired=result==1 && (storage.userData==4 || storage.userData==12);
        // Even if residency verification is inconclusive, release a known
        // acquired request below. Pending/unknown requests are not reused.
        Log("Sidecar lease stage 9: "+std::string(acquired?"PASS":"INCONCLUSIVE")+
            " independent Queue result="+std::to_string(result)+" userData="+
            std::to_string(storage.userData)+" extendedID="+std::to_string(65536u+activeLiveProbe)+
            "; same existing native slot; no new binding");
        return acquired;
    }
    bool ReleaseSecondLease(RE::AnimationFileManagerSingleton* loader,FileFn unload,
        const ale::BindingObservation& before,const ale::BindingObservation& after) {
        auto& storage=leaseStorageBank[activeLiveProbe];
        auto& context=leaseContextBank[activeLiveProbe];
        const bool resident=CurrentProbeStorage().userData==0 &&
            after.state==ale::Residency::resident && before.set==after.set &&
            before.wrapper==after.wrapper && before.binding==after.binding &&
            before.animation==after.animation;
        Log("Sidecar lease stage 10: "+std::string(resident?"PASS":"INCONCLUSIVE")+
            " original request released; second request holds same resident identity");
        // Avoid dereferencing stale objects. Release own request only if
        // current native set and wrapper still match, with known userData.
        if (before.set!=after.set || before.wrapper!=after.wrapper ||
            (storage.userData!=4 && storage.userData!=12)) {
            Log("Sidecar lease stage 11: INCONCLUSIVE identity changed; request retained"); return false;
        }
        const auto result=unload(loader,*reinterpret_cast<const RE::hkbContext*>(&context),
            reinterpret_cast<RE::hkbClipGenerator*>(&storage),nullptr);
        ale::BindingObservation final{};
        const auto desc=LoaderBindingSnapshot(probeCharacter,storage.index,&final);
        const bool released=storage.userData==0 && final.set==before.set &&
            final.wrapper==before.wrapper &&
            (final.state==ale::Residency::absent || final.state==ale::Residency::resident);
        Log("Sidecar lease stage 11: "+std::string(released?"PASS":"INCONCLUSIVE")+
            " second Unload result="+std::to_string(result)+" userData="+
            std::to_string(storage.userData)+" binding={"+desc+"}; no slot reuse authorized");
        return released && resident;
    }

    QueueProbeStorage multiLeaseStorage[2]{};
    QueueContextStorage multiLeaseContext[2]{};
    bool multiLeaseAttempted=false;
    void ProbeMultiLeaseRegistry(RE::AnimationFileManagerSingleton* loader,
        std::uintptr_t table, FileFn unload, const ale::BindingObservation& first) {
        if (multiLeaseAttempted || liveReload || !VerifyNativeReader()) return;
        // Find another already-resident binding in the exact same set.
        // Bound the scan; no Queue for an absent asset in this experiment.
        std::uintptr_t array=0,slot=0,binding=0;
        std::int32_t count=0;
        if (!ReadValue(first.set+0x10,array) || !array ||
            !ReadValue(first.set+0x18,count) || count<=0 || count>65534) return;
        const auto source=CurrentProbeStorage().index;
        std::uint16_t second=0xffff;
        ale::BindingObservation other{};
        for (int n=0;n<count && n<4096;++n) {
            if (n==source || !ReadValue(array+8ULL*n,slot) || !slot ||
                slot==first.wrapper || !ReadValue(slot+0x10,binding) ||
                !binding || binding==first.binding) continue;
            LoaderBindingSnapshot(probeCharacter,static_cast<std::uint16_t>(n),&other);
            if (other.state==ale::Residency::resident && other.set==first.set &&
                other.animation && other.animation!=first.animation) {
                second=static_cast<std::uint16_t>(n); break;
            }
        }
        if (second==0xffff) {
            Log("Sidecar registry stage 12: WAIT distinct resident binding unavailable in first 4096 slots");
            return;
        }
        std::uintptr_t queue=0;
        if (!ReadValue(table+8,queue) ||
            !ExecutableInModule(queue,::GetModuleHandleW(L"AnimationInjector.dll"))) return;
        // Reserve all registry storage before acquiring native requests.
        struct Entry { std::uint32_t id; std::uint16_t native; ale::BindingObservation observed; bool held=false; };
        std::array<Entry,2> registry{{{65536u,source,first,false},{65537u,second,other,false}}};
        multiLeaseAttempted=true;
        for (std::size_t i=0;i<registry.size();++i) {
            auto& e=registry[i];
            auto& storage=multiLeaseStorage[i];
            auto& context=multiLeaseContext[i];
            storage.index=e.native; context.character=CurrentProbeContext().character;
            const auto result=reinterpret_cast<FileFn>(queue)(loader,
                *reinterpret_cast<const RE::hkbContext*>(&context),
                reinterpret_cast<RE::hkbClipGenerator*>(&storage),nullptr);
            e.held=result==1 && (storage.userData==4 || storage.userData==12);
            if (!e.held) break;
        }
        const auto same=[&](const Entry& e) {
            ale::BindingObservation actual{};
            LoaderBindingSnapshot(probeCharacter,e.native,&actual);
            return actual.state==ale::Residency::resident && actual.set==e.observed.set &&
                actual.wrapper==e.observed.wrapper && actual.binding==e.observed.binding &&
                actual.animation==e.observed.animation;
        };
        const auto lookup=[&](std::uint32_t id)->const Entry* {
            for (const auto& e:registry) if (e.id==id && e.held) return &e;
            return nullptr;
        };
        const bool both=registry[0].held && registry[1].held;
        const bool distinct=both && same(registry[0]) && same(registry[1]) &&
            lookup(65536u)==&registry[0] && lookup(65537u)==&registry[1] &&
            !lookup(0) && !lookup(65535u) && !lookup(65538u);
        // Release in reverse order; do not publish native pointers or reuse
        // storage for uncertain requests. Native loader owns actual lifetime.
        bool released=true, isolated=false;
        for (int i=1;i>=0;--i) {
            auto& e=registry[i];
            auto& storage=multiLeaseStorage[i];
            if (!e.held) { released= released && storage.userData==0; continue; }
            ale::BindingObservation current{};
            LoaderBindingSnapshot(probeCharacter,e.native,&current);
            if (current.set!=e.observed.set || current.wrapper!=e.observed.wrapper ||
                (storage.userData!=4 && storage.userData!=12)) { released=false; continue; }
            unload(loader,*reinterpret_cast<const RE::hkbContext*>(&multiLeaseContext[i]),
                reinterpret_cast<RE::hkbClipGenerator*>(&storage),nullptr);
            if (storage.userData==0) e.held=false;
            else released=false;
            if (i==1 && distinct) isolated=!lookup(65537u) && lookup(65536u) && same(registry[0]);
        }
        Log("Sidecar registry stage 12: "+std::string(both?"PASS":"INCONCLUSIVE")+
            " two concurrent loader leases native="+std::to_string(source)+","+std::to_string(second));
        Log("Sidecar registry stage 13: "+std::string(distinct?"PASS":"INCONCLUSIVE")+
            " IDs 65536 and 65537 resolve distinct resident bindings");
        Log("Sidecar registry stage 14: "+std::string(released&&isolated&&!lookup(65536u)&&!lookup(65537u)?"PASS":"INCONCLUSIVE")+
            " reverse release and independent lookup invalidation; existing native slots only");
        if (!released) Log("Sidecar registry: uncertain request retained in process-lifetime storage");
    }

    // Read HKX bytes through the engine's resource stream, independently of
    // native binding indices. Stream owns its resource handle via RAII.
    // This is file access, not Havok object deserialization.
    // Main-thread test registry, lives across both source phases and native
    // request release. It owns only file-derived data, never engine bindings.
    struct alignas(16) IndependentPayload {
        ale::PackRelocated pack;
        std::array<std::uintptr_t,9> vt{};
        alignas(16) std::array<unsigned char,0xb0> view{};
        std::vector<float> expected;
        struct AnnotationRecord {std::uint32_t track;float time;std::string text;};
        std::vector<AnnotationRecord> annotations;
        std::array<std::uint32_t,4> annotationBaseline{};
        std::uintptr_t annotationQuery=0;
        bool annotationReady=false;
        std::vector<std::array<float,4>> motionSamples;
        alignas(16) std::array<unsigned char,0x48> motionView{};
        std::array<std::uintptr_t,5> motionVirtuals{};
        // Private binding representation, not a Havok hkReferencedObject.
        // No native vptr and no engine destructor. Only bounded ABI reads
        // of binding+0x18 and wrapper+0x10 are supported.
        alignas(16) std::array<unsigned char,0x48> bindingView{};
        alignas(16) std::array<unsigned char,0x30> wrapperView{};
        bool bindingReady=false;
        std::uint32_t tracks=0,floats=0;
        float time=0;
        std::uintptr_t partial=0;
        std::uint64_t digest=0;
        std::string name;
    };
    constexpr std::uint64_t independentGeneration=1;
    ale::IndependentRegistry<IndependentPayload> independentRegistry(independentGeneration,ale::AdditionalIds::defaultEnd);
    std::uint32_t IndependentProbeID(){return activeLiveProbe==0?65536u:999999u;}
    std::uint64_t PayloadDigest(const std::vector<unsigned char>& bytes) {
        std::uint64_t h=14695981039346656037ULL;
        for(auto b:bytes)h=(h^b)*1099511628211ULL;
        return h;
    }
    struct alignas(16) IndependentControlView {
        std::shared_ptr<const IndependentPayload> owner;
        std::array<std::uintptr_t,16> vt{};
        alignas(16) std::array<unsigned char,0xb0> animation{};
        alignas(16) std::array<unsigned char,0x48> binding{};
        explicit IndependentControlView(std::shared_ptr<const IndependentPayload> p):owner(std::move(p)) {
            std::copy(owner->vt.begin(),owner->vt.end(),vt.begin());vt[4]=owner->partial;
            animation=owner->view;binding=owner->bindingView;
            const auto table=reinterpret_cast<std::uintptr_t>(vt.data());
            const auto anim=reinterpret_cast<std::uintptr_t>(animation.data());
            std::memcpy(animation.data(),&table,8);
            std::memcpy(binding.data()+0x18,&anim,8);
        }
        IndependentControlView(const IndependentControlView&)=delete;
        IndependentControlView& operator=(const IndependentControlView&)=delete;
    };
    std::unique_ptr<IndependentControlView> independentViews[2];
    bool nativeControlPassed[2]{};
    bool multiFramePassed[2]{};

    bool ControlCodeMatches(std::uintptr_t address,std::size_t size,std::uint32_t expected) {
        if(!size||size>0x400||!ExecutableInModule(address,::GetModuleHandleW(nullptr))||
            !ExecutableInModule(address+size-1,::GetModuleHandleW(nullptr)))return false;
        std::array<unsigned char,0x400> code{};
        SIZE_T n=0;
        if(!::ReadProcessMemory(::GetCurrentProcess(),reinterpret_cast<const void*>(address),code.data(),size,&n)||n!=size)return false;
        std::uint32_t h=2166136261u;
        for(std::size_t i=0;i<size;++i)h=(h^code[i])*16777619u;
        return h==expected;
    }
    // No graph publication, native slot allocation, or native object refcount
    // transfer. Constructor/destructor pair runs on aligned caller storage.
    // The native allocator owns only the weight arrays it creates.
    bool ProbeNativeControl(const IndependentPayload& payload,std::uintptr_t binding,bool independent) {
        const auto base=reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
        const auto ctor=base+0xbd9200, dtor=base+0xbd93b0;
        const auto bridge=base+0xbe0aa0, assign=base+0xbe0af0;
        const bool code=ControlCodeMatches(ctor,0xd2,0x00442dedu)&&
            ControlCodeMatches(base+0xbe07a0,0x1aa,0x587f131fu)&&
            ControlCodeMatches(dtor,0x7f,0x0a07ee01u)&&
            ControlCodeMatches(base+0xbe0950,0x107,0x95a9d259u)&&
            ControlCodeMatches(bridge,0x40,0x26601a91u)&&
            ControlCodeMatches(assign,0x134,0xa25aaf0au)&&
            ControlCodeMatches(payload.partial,0x308,0x80b6a004u);
        std::array<unsigned char,4> frameCode{};
        if(!code||!binding||!payload.tracks||payload.tracks>4096||payload.floats>4096||
            payload.vt[8]!=base+0xc32a60||!ReadValue(payload.vt[8],frameCode)||
            frameCode!=std::array<unsigned char,4>{0x8b,0x41,0x38,0xc3}){
            Log("HKX control stage 76: SKIP exact-build gate");return false;
        }
        // Verify actual animation pointer, track fields, sampler dispatch.
        std::uintptr_t animation=0,vt=0,partial=0;
        std::uint32_t trackCount=0,floatCount=0;
        if(!ReadValue(binding+0x18,animation)||!animation||
            !ReadValue(animation,vt)||!vt||!ReadValue(vt+32,partial)||partial!=payload.partial||
            !ReadValue(animation+0x18,trackCount)||trackCount!=payload.tracks||
            !ReadValue(animation+0x1c,floatCount)||floatCount!=payload.floats){
            Log("HKX control stage 78: SKIP binding/dispatch mismatch");return false;
        }
        struct alignas(16) Storage {std::array<unsigned char,16> head;
            alignas(16) std::array<unsigned char,0xc0> body;
            std::array<unsigned char,16> tail;};
        struct alignas(16) Pose{RE::hkQsTransform value;};
        static_assert(sizeof(Pose)==48);
        auto storage=std::make_unique<Storage>();
        storage->head.fill(0xa5);storage->tail.fill(0xa5);storage->body.fill(0);
        auto* control=storage->body.data();
        std::vector<Pose> poses(payload.tracks+2);
        std::vector<float> floats(payload.floats+8);
        std::memset(poses.data(),0xa5,poses.size()*48);
        std::memset(floats.data(),0xa5,floats.size()*4);
        for(std::size_t i=1;i<=payload.tracks;++i)std::memset(&poses[i],0xff,48);
        for(std::size_t i=4;i<4+payload.floats;++i)floats[i]=std::numeric_limits<float>::quiet_NaN();
        auto guard=[](const void* p,std::size_t n){
            const auto* b=static_cast<const unsigned char*>(p);
            return std::all_of(b,b+n,[](unsigned char c){return c==0xa5;});
        };
        auto getPtr=[&](std::size_t off){std::uintptr_t v=0;std::memcpy(&v,control+off,8);return v;};
        auto getWord=[&](std::size_t off){return ale::PackU32(control+off);};
        using Ctor=void*(*)(void*,const void*,bool,std::int32_t);
        using Dtor=void(*)(void*);
        using Assign=void(*)(void*,const void*);
        using Bridge=void(*)(void*,std::int32_t,RE::hkQsTransform*,std::int32_t,float*,void*);
        const std::string mode=independent?" independent":" native";
        Log("HKX control stage 76: BEGIN"+mode+" placement constructor");
        auto* result=reinterpret_cast<Ctor>(ctor)(control,reinterpret_cast<const void*>(binding),true,2);
        // ctor+0x29 LEA RAX,[RIP+0xdb1088] -> actual derived vtable.
        const auto derivedVT=ctor+0x30+0xdb1088;
        const bool constructed=result==control&&getPtr(0)==derivedVT&&
            guard(storage->head.data(),16)&&guard(storage->tail.data(),16);
        // Check allocation metadata before any subsequent native call.
        auto weights=[&](std::size_t offset,std::uint32_t count){
            const auto ptr=getPtr(offset);
            const auto size=getWord(offset+8),cap=getWord(offset+12);
            if(size!=count||(cap&0xc0000000u)||(cap&0x3fffffffu)<std::max(count,16u)||
                (cap&0x3fffffffu)>8192||!ptr)return false;
            std::vector<unsigned char> bytes(count);
            SIZE_T n=0;
            return !count||(::ReadProcessMemory(::GetCurrentProcess(),reinterpret_cast<const void*>(ptr),
                bytes.data(),bytes.size(),&n)&&n==bytes.size()&&
                std::all_of(bytes.begin(),bytes.end(),[](unsigned char v){return v==255;}));
        };
        const bool weightOK=weights(0x18,payload.tracks)&&weights(0x28,payload.floats);
        const bool attached=getPtr(0x38)==binding;
        const bool emptyListeners=getPtr(0x40)==0&&getWord(0x48)==0&&getWord(0x4c)==0x80000000u&&
            getPtr(0xa8)==0&&getWord(0xb0)==0&&getWord(0xb4)==0x80000000u&&getPtr(0xb8)==0;
        Log("HKX control stage 76: "+std::string(constructed?"PASS":"INCONCLUSIVE")+mode);
        Log("HKX control stage 77: "+std::string(weightOK?"PASS":"INCONCLUSIVE")+mode+" track weight arrays");
        Log("HKX control stage 78: "+std::string(attached?"PASS":"INCONCLUSIVE")+mode+" constructor binding link");
        if(!constructed||!weightOK||!attached||!emptyListeners){
            // An unexpected object shape is not safe to destroy. Quarantine
            // the caller storage, rather than free unknown native arrays.
            storage.release();
            Log("HKX control stage 82: SKIP unexpected constructed state; quarantined storage");
            return false;
        }
        std::memcpy(control+0x10,&payload.time,4);
        Log("HKX control stage 79: BEGIN"+mode+" partial-track bridge");
        reinterpret_cast<Bridge>(bridge)(control,static_cast<std::int32_t>(payload.tracks),&poses[1].value,
            static_cast<std::int32_t>(payload.floats),floats.data()+4,nullptr);
        bool equal=guard(&poses.front(),48)&&guard(&poses.back(),48)&&guard(floats.data(),16)&&
            guard(floats.data()+floats.size()-4,16)&&guard(storage->head.data(),16)&&guard(storage->tail.data(),16);
        std::size_t j=0;
        auto compare=[&](float v){if(j>=payload.expected.size()||!std::isfinite(v)||
            std::abs(v-payload.expected[j])>0.00001f)equal=false;++j;};
        for(std::size_t i=1;i<=payload.tracks;++i){
            std::array<float,12> v{};std::memcpy(v.data(),&poses[i],48);
            for(unsigned k=0;k<12;++k)if(k!=3&&k!=11)compare(v[k]);
        }
        for(std::size_t i=4;i<4+payload.floats;++i)compare(floats[i]);
        equal=equal&&j==payload.expected.size();
        Log("HKX control stage 79: "+std::string(equal?"PASS":"INCONCLUSIVE")+mode+" control-mediated sampling");
        Log("HKX control stage 80: "+std::string(equal?"PASS":"INCONCLUSIVE")+mode+" pose components="+std::to_string(j));
        // Exercise continuous time update only on the verified independent
        // control with empty listener arrays. No graph callbacks or tasks.
        if(independent&&equal) {
            const auto update=base+0xbd9440,full=base+0xc32280,fullBridge=base+0xbe0a60;
            const bool updateCode=ControlCodeMatches(update,0x308,0xdff88dedu);
            const bool fullCode=ControlCodeMatches(full,44,0x6ce40e5bu)&&
                ControlCodeMatches(fullBridge,43,0x63adea3du);
            Log("HKX full dispatch gate: wrapper="+std::to_string(ControlCodeMatches(full,44,0x6ce40e5bu))+" bridge="+std::to_string(ControlCodeMatches(fullBridge,43,0x63adea3du)));
            std::uintptr_t fullSlot=0;
            const bool fullDispatch=fullCode&&ReadValue(vt+24,fullSlot)&&fullSlot==full;
            float duration=0;
            ReadValue(animation+0x14,duration);
            if(updateCode&&std::isfinite(duration)&&duration>0.1f&&emptyListeners&&
                getWord(0x5c)==0x3f800000u&&getWord(0x9c)==0&&getWord(0xa0)==0) {
                using Update=void(*)(void*,float);
                using FullBridge=void(*)(void*,RE::hkQsTransform*,float*,void*);
                using Partial=void(*)(const void*,float,std::int32_t,RE::hkQsTransform*,std::int32_t,float*,void*);
                std::vector<Pose> direct(payload.tracks+2);
                std::vector<float> directFloat(payload.floats+8);
                bool advances=true,matched=true,fullMatched=true;
                float last=payload.time;
                const float dt=std::min(1.0f/60.0f,(duration-last)/64.0f);
                unsigned completed=0;
                Log("HKX control stage 85: BEGIN bounded 32-step native time update");
                for(unsigned frame=0;frame<32;++frame) {
                    reinterpret_cast<Update>(update)(control,dt);
                    float now=0;std::memcpy(&now,control+0x10,4);
                    const bool step=std::isfinite(now)&&now>last&&now<duration&&
                        std::abs(now-(last+dt))<0.0001f&&getPtr(0x38)==binding&&
                        getWord(0xb0)==0&&getWord(0x48)==0;
                    if(!step){advances=false;break;}
                    last=now;
                    auto reset=[&](auto& p,auto& fl){
                        std::memset(p.data(),0xa5,p.size()*48);
                        std::memset(fl.data(),0xa5,fl.size()*4);
                        for(std::size_t i=1;i<=payload.tracks;++i)std::memset(&p[i],0xff,48);
                        for(std::size_t i=4;i<4+payload.floats;++i)fl[i]=std::numeric_limits<float>::quiet_NaN();
                    };
                    auto compareFrames=[&](){
                        bool ok=guard(&poses.front(),48)&&guard(&poses.back(),48)&&
                            guard(&direct.front(),48)&&guard(&direct.back(),48)&&
                            guard(floats.data(),16)&&guard(floats.data()+floats.size()-4,16)&&
                            guard(directFloat.data(),16)&&guard(directFloat.data()+directFloat.size()-4,16);
                        for(std::size_t i=1;i<=payload.tracks;++i){
                            std::array<float,12> a{},b{};
                            std::memcpy(a.data(),&poses[i],48);std::memcpy(b.data(),&direct[i],48);
                            for(unsigned k=0;k<12;++k)if(k!=3&&k!=11)
                                ok=ok&&std::isfinite(a[k])&&std::isfinite(b[k])&&std::abs(a[k]-b[k])<=0.00001f;
                        }
                        for(std::size_t i=4;i<4+payload.floats;++i)
                            ok=ok&&std::isfinite(floats[i])&&std::isfinite(directFloat[i])&&
                                std::abs(floats[i]-directFloat[i])<=0.00001f;
                        return ok;
                    };
                    reset(direct,directFloat);reset(poses,floats);
                    reinterpret_cast<Partial>(payload.partial)(reinterpret_cast<const void*>(animation),now,
                        static_cast<std::int32_t>(payload.tracks),&direct[1].value,
                        static_cast<std::int32_t>(payload.floats),directFloat.data()+4,nullptr);
                    reinterpret_cast<Bridge>(bridge)(control,static_cast<std::int32_t>(payload.tracks),&poses[1].value,
                        static_cast<std::int32_t>(payload.floats),floats.data()+4,nullptr);
                    matched=matched&&compareFrames();
                    if(fullDispatch){
                        reset(poses,floats);
                        reinterpret_cast<FullBridge>(fullBridge)(control,&poses[1].value,floats.data()+4,nullptr);
                        fullMatched=fullMatched&&compareFrames();
                    }
                    ++completed;
                    if(!matched||!fullMatched)break;
                }
                const bool all=advances&&matched&&fullDispatch&&fullMatched&&completed==32;
                multiFramePassed[activeLiveProbe]=all;
                Log("HKX control stage 85: "+std::string(advances&&completed==32?"PASS":"INCONCLUSIVE")+
                    " time advancement frames="+std::to_string(completed));
                Log("HKX control stage 86: "+std::string(matched&&completed==32?"PASS":"INCONCLUSIVE")+
                    " direct/partial bridge pose equivalence");
                Log("HKX control stage 87: "+std::string(!fullDispatch?"SKIP":fullMatched&&completed==32?"PASS":"INCONCLUSIVE")+
                    " full-track virtual dispatch; no live graph");
            } else Log("HKX control stages 85-87: SKIP update/full dispatch gate code="+
                std::to_string(updateCode)+" full="+std::to_string(fullDispatch));
        }
        // Null assignment skips the weight resizing path. Dtor frees the
        // still-owned arrays. Never invoke a deleting destructor.
        reinterpret_cast<Assign>(assign)(control,nullptr);
        const bool detached=getPtr(0x38)==0;
        Log("HKX control stage 82: BEGIN"+mode+" non-deleting destructor");
        reinterpret_cast<Dtor>(dtor)(control);
        const bool cleaned=detached&&getPtr(0x18)==0&&getWord(0x20)==0&&getWord(0x24)==0x80000000u&&
            getPtr(0x28)==0&&getWord(0x30)==0&&getWord(0x34)==0x80000000u&&
            guard(storage->head.data(),16)&&guard(storage->tail.data(),16);
        Log("HKX control stage 82: "+std::string(cleaned?"PASS":"INCONCLUSIVE")+mode+" detach and array cleanup");
        return equal&&cleaned;
    }
    void ProbeAfterNativeRelease() {
        const auto id=IndependentProbeID();
        const auto payload=independentRegistry.acquire(independentGeneration,id);
        if(!payload){Log("HKX independent stage 43: SKIP no validated payload");return;}
        // Recheck actual absence after both loader requests have ended.
        // Do not read old binding or animation pointers.
        ale::BindingObservation state{};
        LoaderBindingSnapshot(probeCharacter,CurrentProbeStorage().index,&state);
        const bool absent=CurrentProbeStorage().userData==0 &&
            leaseStorageBank[activeLiveProbe].userData==0 &&
            state.set==probeSet && state.wrapper==probeWrapper &&
            state.state==ale::Residency::absent;
        const bool preserved=PayloadDigest(payload->pack.bytes)==payload->digest;
        Log("HKX independent stage 43: "+std::string(absent&&preserved?"PASS":"SKIP")+
            " id="+std::to_string(id)+" nativeAbsent="+std::to_string(absent)+
            " privateUnchanged="+std::to_string(preserved));
        if(!absent||!preserved)return;
        const auto base=reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
        std::array<unsigned char,0x308> code{};
        std::array<unsigned char,4> getter{};
        std::uint32_t hash=2166136261u;
        const bool readable=ReadValue(payload->partial,code)&&ReadValue(payload->vt[8],getter);
        for(auto b:code)hash=(hash^b)*16777619u;
        if(!readable||payload->partial!=base+0xc322c0||payload->vt[8]!=base+0xc32a60||
            hash!=0x80b6a004u||getter!=std::array<unsigned char,4>{0x8b,0x41,0x38,0xc3}) {
            Log("HKX independent stage 44: SKIP decoder identity changed");return;
        }
        // Aligned, guarded output; no native object passed to decoder.
        struct alignas(16) Slot{RE::hkQsTransform value;};
        static_assert(sizeof(Slot)==48);
        std::vector<Slot> pose(payload->tracks+2);
        std::vector<float> floats(payload->floats+8);
        std::memset(pose.data(),0xa5,pose.size()*sizeof(Slot));
        std::memset(floats.data(),0xa5,floats.size()*sizeof(float));
        for(std::size_t i=1;i<=payload->tracks;++i)std::memset(&pose[i],0xff,48);
        for(std::size_t i=4;i<4+payload->floats;++i)floats[i]=std::numeric_limits<float>::quiet_NaN();
        using PartialFn=void(*)(const void*,float,std::int32_t,RE::hkQsTransform*,std::int32_t,float*,void*);
        Log("HKX independent stage 44: BEGIN after native binding absent id="+std::to_string(id));
        reinterpret_cast<PartialFn>(payload->partial)(payload->view.data(),payload->time,
            static_cast<std::int32_t>(payload->tracks),&pose[1].value,
            static_cast<std::int32_t>(payload->floats),floats.data()+4,nullptr);
        auto guard=[](const void* p,std::size_t n){
            const auto* b=static_cast<const unsigned char*>(p);
            return std::all_of(b,b+n,[](unsigned char c){return c==0xa5;});
        };
        bool same=guard(&pose.front(),48)&&guard(&pose.back(),48)&&
            guard(floats.data(),16)&&guard(floats.data()+floats.size()-4,16);
        std::size_t j=0;
        auto compare=[&](float v){
            if(j>=payload->expected.size()||!std::isfinite(v)||
                std::abs(v-payload->expected[j])>0.00001f)same=false;
            ++j;
        };
        for(std::size_t i=1;i<=payload->tracks;++i){
            std::array<float,12> a{};std::memcpy(a.data(),&pose[i],48);
            for(unsigned k=0;k<12;++k)if(k!=3&&k!=11)compare(a[k]);
        }
        for(std::size_t i=4;i<4+payload->floats;++i)compare(floats[i]);
        same=same&&j==payload->expected.size()&&PayloadDigest(payload->pack.bytes)==payload->digest;
        Log("HKX independent stage 44: "+std::string(same?"PASS":"INCONCLUSIVE")+
            " post-release pose equivalence id="+std::to_string(id)+" components="+std::to_string(j));
        if(!same||!payload->bindingReady||!nativeControlPassed[activeLiveProbe]){
            Log("HKX control stage 81: SKIP native control or private payload prerequisite");return;
        }
        // Stable local ABI views; install the exact partial sampler in slot 4
        // of a private table, never publish a synthetic vtable to live graph.
        auto owned=std::make_unique<IndependentControlView>(payload);
        if(ControlCodeMatches(base+0xc32280,44,0x6ce40e5bu))owned->vt[3]=base+0xc32280;
        const auto address=reinterpret_cast<std::uintptr_t>(owned.get());
        independentViews[activeLiveProbe]=std::move(owned);
        const bool stable=reinterpret_cast<std::uintptr_t>(independentViews[activeLiveProbe].get())==address;
        Log("HKX control stage 84: "+std::string(stable?"PASS":"INCONCLUSIVE")+
            " stable heap-owned ABI view retained across phases; control itself isolated");
        // Annotation query on a separate private ABI view, using only
        // validated fixup-backed arrays and no live native pointers.
        if(payload->annotationReady&&ControlCodeMatches(payload->annotationQuery,0x114,0xbdec8984u)){
            alignas(16) auto annotationView=payload->view;
            std::memcpy(annotationView.data()+0x28,payload->pack.bytes.data()+payload->pack.animation+0x28,16);
            using Query=std::uint32_t(*)(const void*,float,float);
            float dur=0;std::memcpy(&dur,annotationView.data()+0x14,4);
            bool queryOK=std::isfinite(dur)&&dur>0;
            for(unsigned w=0;queryOK&&w<4;++w){
                const auto count=reinterpret_cast<Query>(payload->annotationQuery)(annotationView.data(),dur*float(w)*0.25f,dur*0.25f);
                queryOK=count==payload->annotationBaseline[w];
            }
            Log("HKX live stage 106: "+std::string(queryOK?"PASS":"INCONCLUSIVE")+
                " native/private count query after native unload; no event dispatch");
        }else Log("HKX live stage 106: SKIP annotation gate");
        Log("HKX live stage 110: OBSERVED private virtual storage expanded to 16 slots; only verified sampling slots installed");
        if(payload->motionSamples.size()>=2){
            float dur=0;std::memcpy(&dur,payload->motionView.data()+0x30,4);
            std::uintptr_t ptr=0;std::memcpy(&ptr,payload->motionView.data()+0x38,8);
            const bool owned=ptr==reinterpret_cast<std::uintptr_t>(payload->motionSamples.data())&&
                std::isfinite(dur)&&dur>0;
            Log("HKX live stage 114 post-unload: "+std::string(owned?"PASS":"INCONCLUSIVE")+
                " owned motion sample storage");
            bool finite=owned;
            if(owned){
                const auto& samples=payload->motionSamples;
                for(const auto& sample:samples)for(float x:sample)finite=finite&&std::isfinite(x);
            }
            Log("HKX live stage 115: SKIP native root motion sampler helper not verified; private samples finite="+std::to_string(finite));
            Log("HKX live stage 116: SKIP native delta ABI not verified");
        }else Log("HKX live stages 114-116: SKIP no reconstructed root motion");
        // Validate independently owned annotation record bytes after native
        // unload against the original relocated file, including text offsets.
        bool recordsOK=true;
        std::size_t recordIndex=0;
        const auto& pk=payload->pack;
        const auto trackEdge=pk.edges.find(pk.animation+0x28);
        const auto trackCount=ale::PackU32(pk.bytes.data()+pk.animation+0x30);
        if(trackCount&&trackEdge==pk.edges.end())recordsOK=false;
        for(unsigned track=0;recordsOK&&track<trackCount;++track){
            const auto off=trackEdge->second+std::size_t(track)*24;
            if(off>pk.bytes.size()||pk.bytes.size()-off<24){recordsOK=false;break;}
            const auto count=ale::PackU32(pk.bytes.data()+off+16);
            const auto entries=pk.edges.find(off+8);
            if(count&&(entries==pk.edges.end()||entries->second>pk.bytes.size()||
                std::size_t(count)>(pk.bytes.size()-entries->second)/16)){recordsOK=false;break;}
            for(unsigned i=0;recordsOK&&i<count;++i){
                const auto field=entries->second+std::size_t(i)*16;
                const auto textEdge=pk.edges.find(field+8);
                if(recordIndex>=payload->annotations.size()||textEdge==pk.edges.end()){recordsOK=false;break;}
                const auto& record=payload->annotations[recordIndex++];
                float time=0;std::memcpy(&time,pk.bytes.data()+field,4);
                const auto pos=textEdge->second;
                recordsOK=record.track==track&&record.time==time&&pos<pk.bytes.size()&&
                    record.text.size()<pk.bytes.size()-pos&&pk.bytes[pos+record.text.size()]==0&&
                    std::memcmp(pk.bytes.data()+pos,record.text.data(),record.text.size())==0;
            }
        }
        recordsOK=recordsOK&&recordIndex==payload->annotations.size();
        Log("HKX live stage 132: SKIP native annotation output ownership unverified");
        Log("HKX live stage 117: "+std::string(recordsOK&&recordIndex?"PASS":recordsOK?"SKIP":"INCONCLUSIVE")+
            " owned record/file equivalence after unload; native GetAnnotations output not invoked");
        const bool independentOK=stable&&ProbeNativeControl(*payload,
            reinterpret_cast<std::uintptr_t>(independentViews[activeLiveProbe]->binding.data()),true);
        Log("HKX control stage 81: "+std::string(independentOK?"PASS":"INCONCLUSIVE")+
            " extended ID="+std::to_string(id)+" isolated control with private binding after native unload");
        const bool unchanged=PayloadDigest(payload->pack.bytes)==payload->digest&&
            independentRegistry.acquire(independentGeneration,id)==payload;
        Log("HKX control stage 83: "+std::string(independentOK&&unchanged?"PASS":"INCONCLUSIVE")+
            " payload survived control destruction; no live graph publication");

    }
    void FinishIndependentRegistry() {
        auto a=independentRegistry.acquire(independentGeneration,65536);
        auto b=independentRegistry.acquire(independentGeneration,999999);
        const bool both=a&&b&&a!=b&&a->pack.bytes.data()!=b->pack.bytes.data()&&
            a->name!=b->name&&PayloadDigest(a->pack.bytes)==a->digest&&
            PayloadDigest(b->pack.bytes)==b->digest;
        Log("HKX independent stage 47: "+std::string(both?"PASS":"INCONCLUSIVE")+
            " two distinct persistent payloads resolved by extended IDs");
        // Registry is not exposed to native lookup. A retained shared handle
        // protects the private bytes even after its numeric ID is removed.
        const bool removed=independentRegistry.erase(independentGeneration,65536);
        const bool survives=removed&&a&&!independentRegistry.acquire(independentGeneration,65536)&&
            PayloadDigest(a->pack.bytes)==a->digest&&b&&
            independentRegistry.acquire(independentGeneration,999999)==b;
        independentRegistry.retire();
        const bool retired=independentRegistry.size()==0&&
            !independentRegistry.acquire(independentGeneration,999999);
        const bool bindingLifetime=survives&&retired&&a&&b&&a->bindingReady&&b->bindingReady&&
            a->wrapperView.data()!=b->wrapperView.data();
        const bool stableViews=independentViews[0]&&independentViews[1]&&
            independentViews[0]->owner==a&&independentViews[1]->owner==b&&
            independentViews[0]->animation.data()!=independentViews[1]->animation.data();
        Log("HKX live stage 90: SKIP live graph publication; annotation/root motion/virtual lifetime unverified; isolated multi-frame="+
            std::to_string(multiFramePassed[0]&&multiFramePassed[1]));
        const bool ownedAfterRetire=retired&&stableViews&&
            PayloadDigest(independentViews[0]->owner->pack.bytes)==independentViews[0]->owner->digest&&
            PayloadDigest(independentViews[1]->owner->pack.bytes)==independentViews[1]->owner->digest;
        Log("HKX live stage 96: "+std::string(ownedAfterRetire?"PASS":"INCONCLUSIVE")+
            " private views retain payload after registry retirement; no native clip ownership");
        const bool fallbackOnly=readerTelemetry&&VerifyNativeReader()&&
            readerTelemetry->privateArray==0&&readerTelemetry->extendedWrapper==0;
        Log("HKX live stage 98: "+std::string(fallbackOnly?"PASS":"INCONCLUSIVE")+
            " native reader remains fallback-only; no live extended binding published");
        Log("HKX live stage 126 summary: matched callback pairs="+std::to_string(lifecycleMatched.load(std::memory_order_relaxed))+"; no ownership transfer");
        Log("HKX live stage 119: "+std::string(ownedAfterRetire?"PASS":"INCONCLUSIVE")+
            " independent payload ownership only; no native graph ownership transfer");
        Log("HKX live stage 111: SKIP native clip ownership transfer not proven; private control destruction only");
        Log("HKX live stage 152: SKIP live publication blocked; producer overflow, full virtual ABI and native ownership not proven");
        Log("HKX live stage 104: SKIP publication blocked; full sampling="+
            std::to_string(multiFramePassed[0]&&multiFramePassed[1])+
            " real clip lifetime, root motion, event dispatch and producer registration not proven");
        std::shared_ptr<const IndependentPayload> lease=stableViews?independentViews[0]->owner:nullptr;
        independentViews[0].reset();independentViews[1].reset();
        const bool leaseOK=lease&&retired&&PayloadDigest(lease->pack.bytes)==lease->digest&&lease->bindingReady;
        Log("HKX live stage 127: "+std::string(leaseOK?"PASS":"INCONCLUSIVE")+
            " independent binding lease survives view and registry retirement; not a live clip lease");
        if(leaseOK&&previousDeactivate.load(std::memory_order_acquire)){
            std::scoped_lock lock(lifecycleMutex);
            diagnosticLease=lease;
            diagnosticLeaseReady.store(true,std::memory_order_release);
        }
        Log("HKX live stage 133: "+std::string(diagnosticLeaseReady.load(std::memory_order_acquire)?"OBSERVED":"SKIP")+
            " bounded independent payload lease available; not published to native graph");
        lease.reset();
        Log("HKX control stage 84 final: "+std::string(stableViews?"PASS":"INCONCLUSIVE")+
            " both stable views retained until suite retirement");
        std::weak_ptr<const IndependentPayload> weakA=a,weakB=b;
        a.reset();b.reset();
        const bool retainedA=diagnosticLeaseReady.load(std::memory_order_acquire)?!weakA.expired():weakA.expired();
        Log("HKX binding stage 58: "+std::string(bindingLifetime&&retainedA&&weakB.expired()?"PASS":"INCONCLUSIVE")+
            " registry retirement and private binding ownership cleanup; no native destructor");
        Log("HKX binding stage 66: "+std::string(bindingLifetime&&retainedA&&weakB.expired()?"PASS":"INCONCLUSIVE")+
            " combined private registry lifetime; no native control ownership established");
        Log("HKX independent stage 50: "+std::string(survives&&retired?"PASS":"INCONCLUSIVE")+
            " erase, retained handle, generation retirement and cleanup; no native slots");
    }

    std::optional<ale::SkeletonData> CopyGraphSkeleton(const RE::hkaSkeleton& s,std::string& reason);
    // Called only with the existing manager update lock held. CommonLib
    // declares poseLocal opaque; Active Ragdoll's Skyrim layout describes
    // it as contiguous hkQsTransform values. Require exact skeleton count,
    // alignment, two matching numeric copies and stable graph links.
    // No calls to unknown native methods or graph writes.
    ale::GraphPoseReport ObserveGraphLocalPose(const RE::hkbCharacter& character,
        const ale::SkeletonData& target,const std::string& label){
        const auto address=reinterpret_cast<std::uintptr_t>(&character);
        std::uintptr_t pose=0,setup=0,behavior=0;
        std::int32_t count=0;
        std::int16_t lod=0,lodTracks=0;
        if(!ReadValue(address+0x90,pose)||!ReadValue(address+0x98,count)||
           !ReadValue(address+0x50,setup)||!ReadValue(address+0x58,behavior)||
           !ReadValue(address+0x20,lod)||!ReadValue(address+0x22,lodTracks)||
           !pose||!setup||!behavior||pose%16||count<=0||count>4096||
           std::size_t(count)!=target.reference.size()){
            Log("HKX live stage 188: INCONCLUSIVE source="+label+
                " poseCount="+std::to_string(count)+" skeletonBones="+
                std::to_string(target.reference.size())+" reason=pose-layout-or-count");return {};
        }
        static_assert(sizeof(RE::hkQsTransform)==sizeof(ale::GraphPoseLanes));
        const auto* nativeSetup=character.setup.get();
        const auto* nativeSkeleton=nativeSetup?nativeSetup->animationSkeleton.get():nullptr;
        if(reinterpret_cast<std::uintptr_t>(nativeSetup)!=setup||!nativeSkeleton){
            Log("HKX live stage 188: INCONCLUSIVE source="+label+" reason=animation-skeleton-link");return {};
        }
        const ale::SnapshotLifetime initial{address,setup,behavior,
            reinterpret_cast<std::uintptr_t>(nativeSkeleton),pose,count,lod,lodTracks};
        std::vector<ale::GraphPoseLanes> first(count),second(count);
        auto read=[&](auto& dst){
            SIZE_T got=0;
            const auto n=dst.size()*sizeof(ale::GraphPoseLanes);
            return ::ReadProcessMemory(::GetCurrentProcess(),reinterpret_cast<const void*>(pose),
                dst.data(),n,&got)&&got==n;
        };
        if(!read(first)||!read(second)){
            Log("HKX live stage 188: INCONCLUSIVE source="+label+" reason=pose-copy");return {};
        }
        ale::SnapshotLifetime final;final.character=address;
        const bool copied=ReadValue(address+0x90,final.pose)&&
            ReadValue(address+0x98,final.count)&&ReadValue(address+0x50,final.setup)&&
            ReadValue(address+0x58,final.behavior)&&ReadValue(address+0x20,final.lod)&&
            ReadValue(address+0x22,final.lodTracks);
        if(copied&&final.setup==setup&&character.setup.get()==nativeSetup)
            final.skeleton=reinterpret_cast<std::uintptr_t>(nativeSetup->animationSkeleton.get());
        const bool stable=copied&&ale::StableSnapshotLifetime(initial,final);
        auto report=ale::InspectGraphPose(target,first,second,stable);
        const auto& e=report.referenceErrors;
        Log("HKX live stage 188: "+std::string(report.status==ale::GraphPoseStatus::Observed?"OBSERVED":"INCONCLUSIVE")+
            " source="+label+" status="+ale::GraphPoseStatusName(report.status)+
            " poseCount="+std::to_string(count)+" changedBones="+std::to_string(report.changedBones)+
            " currentLOD="+std::to_string(lod)+" lodTracks="+std::to_string(lodTracks)+
            " stableGraphLinks="+std::to_string(stable)+
            " referenceCompared="+std::to_string(e.frames)+
            " translationDelta="+std::to_string(e.translation.value)+
            " rotationDeltaDegrees="+std::to_string(e.rotationDegrees.value)+
            " scaleDelta="+std::to_string(e.scale.value)+
            "; graph-local snapshot candidate, not an isolated clip or mapping proof");
        if(report.status!=ale::GraphPoseStatus::Observed)return report;
        for(std::size_t i=0;i<report.bones.size();++i){
            const auto& p=report.bones[i];
            std::ostringstream line;
            line<<std::setprecision(9)<<"  stage189 source="<<label<<" bone="<<i
                <<" name="<<target.boneNames[i]<<" parent="<<target.parents[i]
                <<" translation="<<p.translation[0]<<","<<p.translation[1]<<","<<p.translation[2]
                <<" rotation="<<p.rotation[0]<<","<<p.rotation[1]<<","<<p.rotation[2]<<","<<p.rotation[3]
                <<" scale="<<p.scale[0]<<","<<p.scale[1]<<","<<p.scale[2];
            Log(line.str());
        }
        Log("HKX live stage 189: OBSERVED source="+label+
            " indexedBones="+std::to_string(report.bones.size())+
            " floatOutputAvailable=0 isolatedClip=0 mappingAuthorized=0 nativePlaybackVerified=0");
        return report;
    }
    void ReportSnapshotAdapter(const ale::SplineClip& clip,const ale::SplinePoseBinding& binding,
        const ale::SkeletonData& target,const ale::GraphPoseReport& graph,bool allowHypothesis,
        const std::string& label){
        const auto r=ale::ProbeSnapshotAdapter(clip,binding,target,graph,allowHypothesis);
        Log("HKX live stage 190: "+std::string(r.status==ale::SnapshotAdapterStatus::Passed?"PASS":"INCONCLUSIVE")+
            " source="+label+" status="+ale::SnapshotAdapterName(r.status)+
            " mappingShape="+std::to_string(static_cast<unsigned>(r.mapping.shape))+
            " metadataIssue="+ale::MappingMetadataIssueName(r.mapping.issue)+
            " hypothesis="+std::to_string(r.hypothesis)+" samples="+std::to_string(r.samples)+
            " addressedBones="+std::to_string(r.addressedBones)+
            " untouchedBones="+std::to_string(r.untouchedBones)+
            " lockedTranslations="+std::to_string(r.lockedTranslations)+
            " addressedFloats="+std::to_string(r.addressedFloats)+
            " untouchedFloats="+std::to_string(r.untouchedFloats)+
            " translationError="+std::to_string(r.addressedErrors.translation.value)+
            " rotationErrorDegrees="+std::to_string(r.addressedErrors.rotationDegrees.value)+
            " scaleError="+std::to_string(r.addressedErrors.scale.value)+
            " baselineReferenceScaleDelta="+std::to_string(r.baselineReferenceErrors.scale.value)+
            "; private transport only, floats use reference defaults, lock policy experimental, isolatedClip=0 mappingAuthorized=0 nativePlaybackVerified=0");
        const auto indexed=ale::CompareIndexedBaseline(clip,binding,target,graph,r);
        Log("HKX live stage 192: "+std::string(indexed.compared?"OBSERVED":"INCONCLUSIVE")+
            " source="+label+" comparedBones="+std::to_string(indexed.comparedBones)+
            " hypothesis="+std::to_string(indexed.hypothesis)+
            " lockedBones="+std::to_string(indexed.lockedBones)+
            " midpointTranslationDelta="+std::to_string(indexed.deltas.translation.value)+
            " midpointRotationDeltaDegrees="+std::to_string(indexed.deltas.rotationDegrees.value)+
            " midpointScaleDelta="+std::to_string(indexed.deltas.scale.value)+
            "; unsynchronized graph baseline versus raw clip midpoint, NOT parity or effective mapping");
        Log("HKX live stage 193: BLOCKED source="+label+
            " graphSnapshotObserved="+std::to_string(graph.status==ale::GraphPoseStatus::Observed)+
            " privateAdapterPassed="+std::to_string(r.status==ale::SnapshotAdapterStatus::Passed)+
            " indexedBaselineCompared="+std::to_string(indexed.compared)+
            " isolatedClipOutputVerified=0 effectiveMappingVerified=0 nativeBlendVerified=0 nativeLifetimeVerified=0 "+
            " nativePublicationAuthorized=0; require clip-specific timed output and actual ownership/consumer ABI");
    }
    void ProbeIndependentHKX(const std::string& name,const ale::BindingObservation& native) {
        if (liveReload) return;
        auto path=name;
        std::replace(path.begin(),path.end(),'/',static_cast<char>(92));
        auto lower=path;
        std::transform(lower.begin(),lower.end(),lower.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
        if (lower.starts_with("data\\meshes\\")) path.erase(0,5);
        else if (!lower.starts_with("meshes\\")) path="meshes\\actors\\character\\"+path;
        const fs::path resource(path);
        if (resource.is_absolute() || resource.has_root_name() ||
            std::any_of(resource.begin(),resource.end(),[](const auto& part){return part=="..";})) {
            Log("HKX resource stage 16: SKIP unexpected resource path"); return;
        }
        std::array<unsigned char,64> header{};
        bool opened=false,read=false;
        {
            RE::BSResourceNiBinaryStream stream(path.c_str());
            opened=stream.good();
            if (opened) read=stream.read(header.data(),static_cast<std::uint32_t>(header.size()));
        }
        Log("HKX resource stage 16: "+std::string(opened&&read?"PASS":"INCONCLUSIVE")+
            " independent engine resource stream path="+path+
            " opened="+std::to_string(opened)+" read64="+std::to_string(read)+
            "; stream closed; no slot allocation");
        if (!read) return;
        constexpr std::array<unsigned char,8> magic{0x57,0xe0,0xe0,0x57,0x10,0xc0,0xc0,0x10};
        const bool packfile=std::equal(magic.begin(),magic.end(),header.begin());
        std::ostringstream bytes;
        for (auto b:header) bytes<<std::hex<<std::setw(2)<<std::setfill('0')<<static_cast<unsigned>(b)<<" ";
        Log("HKX resource stage 17: "+std::string(packfile?"PASS":"INCONCLUSIVE")+
            " packfile magic="+std::to_string(packfile)+" header="+bytes.str()+
            "; no Havok object created");
        if (!packfile) return;
        // Reopen stream from offset zero, read only declared packfile extent.
        // No seek assumptions; hard cap protects against corrupt size fields.
        const auto sections=ale::PackU32(header.data()+20);
        if (!sections || sections>32) { Log("HKX pack stage 18: SKIP section count"); return; }
        std::vector<unsigned char> data(64+48ULL*sections);
        RE::BSResourceNiBinaryStream full(path.c_str());
        if (!full.good() || !full.read(data.data(),static_cast<std::uint32_t>(data.size()))) {
            Log("HKX pack stage 18: INCONCLUSIVE section read"); return;
        }
        const auto layout=ale::InspectPack(data,false);
        Log("HKX pack stage 18: "+std::string(layout.tables?"PASS":"INCONCLUSIVE")+
            " sections="+std::to_string(layout.sections.size())+
            " extent="+std::to_string(layout.extent)+" reason="+layout.error);
        if (!layout.tables) return;
        for (const auto& section:layout.sections)
            Log("HKX section: "+section.tag+" start="+std::to_string(section.start)+
                " local="+std::to_string(section.local)+" global="+std::to_string(section.global)+
                " virtual="+std::to_string(section.virt)+" exports="+std::to_string(section.exports)+
                " imports="+std::to_string(section.imports)+" end="+std::to_string(section.end));
        const auto prefix=data.size();
        data.resize(layout.extent);
        if (data.size()>prefix && !full.read(data.data()+prefix,static_cast<std::uint32_t>(data.size()-prefix))) {
            Log("HKX pack stage 19: INCONCLUSIVE full extent read"); return;
        }
        const auto parsed=ale::InspectPack(data,true);
        Log("HKX pack stage 19: "+std::string(parsed.fixups?"PASS":"INCONCLUSIVE")+
            " local="+std::to_string(parsed.locals)+" global="+std::to_string(parsed.globals)+
            " virtual="+std::to_string(parsed.virtuals)+" reason="+parsed.error+
            "; no fixups applied");
        for (const auto& name:parsed.classes) Log("HKX virtual class: "+name);
        if (!parsed.fixups) return;
        const auto privateData=ale::RelocatePack(data,parsed);
        for (const auto& overlap:privateData.finishOverlaps) Log("HKX finish/pointer overlap: "+overlap);
        Log("HKX reconstruction stage 21: "+std::string(privateData.relocated?"PASS":"INCONCLUSIVE")+
            " private pointer fixups="+std::to_string(privateData.edges.size())+
            " reason="+privateData.error+"; no vtable installation");
        Log("HKX reconstruction stage 22: "+std::string(!privateData.relocated?"SKIP":privateData.linked?"PASS":"INCONCLUSIVE")+
            " binding offset="+std::to_string(privateData.binding)+
            " animation offset="+std::to_string(privateData.animation)+
            " reason="+privateData.error);
        if (!privateData.linked) return;
        ale::BindingObservation current{};
        LoaderBindingSnapshot(probeCharacter,CurrentProbeStorage().index,&current);
        if (current.state!=ale::Residency::resident || current.set!=native.set ||
            current.wrapper!=native.wrapper || current.binding!=native.binding ||
            current.animation!=native.animation) {
            Log("HKX reconstruction stage 23: SKIP native identity changed"); return;
        }
        std::uint32_t type=0,tracks=0,floatTracks=0,transformMap=0,floatMap=0;
        float duration=0;
        unsigned char blend=0;
        const bool readNative=ReadValue(current.animation+0x10,type) &&
            ReadValue(current.animation+0x14,duration) &&
            ReadValue(current.animation+0x18,tracks) &&
            ReadValue(current.animation+0x1c,floatTracks) &&
            ReadValue(current.binding+0x28,transformMap) &&
            ReadValue(current.binding+0x38,floatMap) &&
            ReadValue(current.binding+0x40,blend);
        const bool match=readNative && type==privateData.type &&
            std::isfinite(duration) && std::abs(duration-privateData.duration)<0.00001f &&
            tracks==privateData.tracks && floatTracks==privateData.floatTracks &&
            transformMap==privateData.transformMap && floatMap==privateData.floatMap &&
            blend==privateData.blend;
        Log("HKX reconstruction stage 23: "+std::string(match?"PASS":"INCONCLUSIVE")+
            " scalar layout comparison nativeRead="+std::to_string(readNative)+
            " type="+std::to_string(type)+"/"+std::to_string(privateData.type)+
            " duration="+std::to_string(duration)+"/"+std::to_string(privateData.duration)+
            " tracks="+std::to_string(tracks)+"/"+std::to_string(privateData.tracks)+
            " floatTracks="+std::to_string(floatTracks)+"/"+std::to_string(privateData.floatTracks)+
            " transformMap="+std::to_string(transformMap)+"/"+std::to_string(privateData.transformMap)+
            " floatMap="+std::to_string(floatMap)+"/"+std::to_string(privateData.floatMap)+
            " blend="+std::to_string(blend)+"/"+std::to_string(privateData.blend)+
            "; native/private; not a playable Havok object");
        if (!match) return;
        const REL::Relocation<std::uintptr_t> splineVT{RE::VTABLE_hkaSplineCompressedAnimation[0]};
        const REL::Relocation<std::uintptr_t> bindingVT{RE::VTABLE_hkaAnimationBinding[0]};
        std::uintptr_t actualSpline=0,actualBinding=0,sampler=0,frameCount=0;
        const auto exe=::GetModuleHandleW(nullptr);
        const bool verified=ReadValue(current.animation,actualSpline) &&
            ReadValue(current.binding,actualBinding) &&
            actualSpline==splineVT.address() && actualBinding==bindingVT.address() &&
            ReadValue(actualSpline+6*sizeof(void*),sampler) &&
            ReadValue(actualSpline+8*sizeof(void*),frameCount) &&
            ExecutableInModule(sampler,exe) && ExecutableInModule(frameCount,exe);
        Log("HKX sampling stage 24: "+std::string(verified?"PASS":"INCONCLUSIVE")+
            " native spline/binding vtables and individual-transform sampler verified");
        if (!verified) return;
        // Inspect the native sampling function for subsequent ABI review.
        // Do not invoke it with a fabricated C++ object.
        static bool sampledCode=false;
        if (!sampledCode) {
            sampledCode=true;
            SnapshotLoaderEntry(sampler,"spline individual transform sampler");
            SnapshotLoaderEntry(frameCount,"spline original frame count");
        }
        // Check that the private payload's pointer graph does not depend on
        // native object addresses. No native vptr installed and no finishing.
        bool independent=true;
        for (const auto& [from,to]:privateData.edges) {
            std::uintptr_t ptr=0;
            std::memcpy(&ptr,privateData.bytes.data()+from,8);
            independent=independent && ptr==reinterpret_cast<std::uintptr_t>(privateData.bytes.data()+to);
        }
        Log("HKX sampling stage 25: SKIP object finishing ABI not verified; private pointer isolation="+
            std::string(independent?"PASS":"FAIL"));
        // 0.7.7 crash: individual sampler RVA C325D0 +142 reads
        // [animation+0x78] as a uint32 offset array. Some valid clips
        // omit that optional array. Never invoke either sampling API
        // until their prerequisites and runtime ABI are established.
        if (!independent) return;
        for (const auto offset:std::array<unsigned,5>{0x58,0x68,0x78,0x88,0x98}) {
            std::uintptr_t pointer=0;
            std::int32_t count=0;
            const bool read=ReadValue(current.animation+offset,pointer) &&
                ReadValue(current.animation+offset+8,count);
            const auto edge=privateData.edges.find(privateData.animation+offset);
            std::ostringstream line;
            line<<"HKX spline array: +0x"<<std::hex<<offset<<std::dec
                <<" nativeRead="<<read<<" nativePointer="<<(pointer?"present":"null")
                <<" count="<<count<<" privateFixup="<<(edge!=privateData.edges.end());
            Log(line.str());
        }
        // Full-track path discovery, not a call. CommonLib hkaAnimation
        // vtable slots 3/4 are SampleTracks/SamplePartialTracks.
        std::uintptr_t fullSampler=0,partialSampler=0;
        const bool fullVerified=ReadValue(actualSpline+3*sizeof(void*),fullSampler) &&
            ReadValue(actualSpline+4*sizeof(void*),partialSampler) &&
            ExecutableInModule(fullSampler,exe) && ExecutableInModule(partialSampler,exe);
        Log("HKX full-track stage 27: "+std::string(fullVerified?"PASS":"INCONCLUSIVE")+
            " executable full/partial sampler entries; cache contract not established");
        static bool fullCodeCaptured=false;
        if(fullVerified && !fullCodeCaptured) {
            fullCodeCaptured=true;
            SnapshotLoaderEntry(fullSampler,"spline full-track sampler");
            if(partialSampler!=fullSampler) SnapshotLoaderEntry(partialSampler,"spline partial-track sampler");
        }
        // Compare actual compressed byte payload, not just pointer presence.
        // Layout inferred from verified native instructions and serialized
        // fields. Only bounded copies of primitive arrays, no native calls.
        const auto privateRange=[&](std::size_t off,std::size_t size) {
            for(const auto& sec:parsed.sections)
                if(off>=sec.start && off<=std::size_t(sec.start)+sec.local &&
                    size<=std::size_t(sec.start)+sec.local-off) return true;
            return false;
        };
        if(!privateRange(privateData.animation,0xb0)) {
            Log("HKX full-track stage 28: SKIP spline header bounds"); return;
        }
        const auto* pa=privateData.bytes.data()+privateData.animation;
        bool arraysMatch=true;
        std::size_t compared=0;
        for(const auto off:std::array<unsigned,5>{0x58,0x68,0x78,0x88,0x98}) {
            const auto pc=ale::PackU32(pa+off+8);
            const auto edge=privateData.edges.find(privateData.animation+off);
            std::uintptr_t np=0;
            std::uint32_t nc=0;
            const bool got=ReadValue(current.animation+off,np) &&
                ReadValue(current.animation+off+8,nc);
            const auto stride=off==0x98?1u:4u;
            const auto length=std::uint64_t(pc)*stride;
            bool equal=false;
            if(got && nc==pc && length<=ale::PackMax) {
                if(!pc) equal=!np && edge==privateData.edges.end();
                else if(np && edge!=privateData.edges.end() &&
                    privateRange(edge->second,static_cast<std::size_t>(length))) {
                    std::vector<unsigned char> nativeBytes(static_cast<std::size_t>(length));
                    SIZE_T copied=0;
                    equal=::ReadProcessMemory(::GetCurrentProcess(),reinterpret_cast<const void*>(np),
                        nativeBytes.data(),nativeBytes.size(),&copied) &&
                        copied==nativeBytes.size() &&
                        std::equal(nativeBytes.begin(),nativeBytes.end(),
                            privateData.bytes.data()+edge->second);
                    if(equal) compared+=nativeBytes.size();
                }
            }
            arraysMatch=arraysMatch&&equal;
            std::ostringstream msg;
            msg<<"HKX payload comparison +0x"<<std::hex<<off<<std::dec
                <<" native/private count="<<nc<<"/"<<pc<<" bytes="<<length<<" equal="<<equal;
            Log(msg.str());
        }
        Log("HKX full-track stage 28: "+std::string(arraysMatch?"PASS":"INCONCLUSIVE")+
            " compressed payload and offset arrays matched bytes="+std::to_string(compared));
        // Inspect block boundaries in the private byte stream. Individual
        // track tables may legitimately be absent; block data is distinct.
        const auto frames=ale::PackU32(pa+0x38),blocks=ale::PackU32(pa+0x3c);
        const auto maxFrames=ale::PackU32(pa+0x40),mask=ale::PackU32(pa+0x44);
        const auto blockCount=ale::PackU32(pa+0x60),floatBlockCount=ale::PackU32(pa+0x70);
        const auto dataSize=ale::PackU32(pa+0xa0);
        const auto blockEdge=privateData.edges.find(privateData.animation+0x58);
        const auto floatEdge=privateData.edges.find(privateData.animation+0x68);
        const auto dataEdge=privateData.edges.find(privateData.animation+0x98);
        bool valid=frames>0 && blocks>0 && blocks<=100000 &&
            maxFrames>=2 && maxFrames<=256 &&
            blockCount==blocks && floatBlockCount==blocks &&
            dataSize>0 && mask<=dataSize &&
            std::uint64_t(mask)>=std::uint64_t(tracks)*4 &&
            blockEdge!=privateData.edges.end() && floatEdge!=privateData.edges.end() &&
            dataEdge!=privateData.edges.end() &&
            privateRange(blockEdge->second,std::size_t(blocks)*4) &&
            privateRange(floatEdge->second,std::size_t(blocks)*4) &&
            privateRange(dataEdge->second,dataSize);
        if(valid) {
            const auto* bo=privateData.bytes.data()+blockEdge->second;
            const auto* fo=privateData.bytes.data()+floatEdge->second;
            for(std::uint32_t i=0;i<blocks;++i) {
                const auto start=ale::PackU32(bo+i*4);
                const auto end=i+1<blocks?ale::PackU32(bo+(i+1)*4):dataSize;
                const auto floats=ale::PackU32(fo+i*4);
                if(start>=end || end>dataSize || mask>end-start || floats>end-start) {
                    valid=false;break;
                }
            }
        }
        Log("HKX full-track stage 29: "+std::string(valid?"PASS":"INCONCLUSIVE")+
            " frames="+std::to_string(frames)+" blocks="+std::to_string(blocks)+
            " maxFrames="+std::to_string(maxFrames)+" maskBytes="+std::to_string(mask)+
            " compressedBytes="+std::to_string(dataSize)+
            "; block bounds only, no pose decoding");
        // Full-track entry is a wrapper around slot 4. The observed
        // 1.6.1170 partial implementation takes full counts, uses block
        // offsets +0x58/+0x68 and payload +0x98; it does not access
        // individual arrays +0x78/+0x88 or its incoming cache argument.
        // Verify the entire observed partial body (including RET).
        constexpr std::array<unsigned char,44> fullExpected{
            0x48,0x83,0xec,0x48,0x48,0x8b,0x44,0x24,0x70,0x48,0x8b,0x11,0x48,0x89,0x44,0x24,
            0x30,0x8b,0x41,0x1c,0x4c,0x89,0x4c,0x24,0x28,0x4d,0x8b,0xc8,0x44,0x8b,0x41,0x18,
            0x89,0x44,0x24,0x20,0xff,0x52,0x20,0x48,0x83,0xc4,0x48,0xc3
        };
        std::array<unsigned char,44> fullBytes{};
        std::array<unsigned char,0x308> partialBytes{};
        std::array<unsigned char,4> frameBytes{};
        std::uint32_t hash=2166136261u;
        const auto base=reinterpret_cast<std::uintptr_t>(exe);
        const bool codeOK=fullVerified &&
            fullSampler==base+0xc32280 && partialSampler==base+0xc322c0 &&
            frameCount==base+0xc32a60 &&
            ReadValue(fullSampler,fullBytes) && fullBytes==fullExpected &&
            ReadValue(partialSampler,partialBytes) &&
            ReadValue(frameCount,frameBytes) &&
            frameBytes==std::array<unsigned char,4>{0x8b,0x41,0x38,0xc3};
        for(auto byte:partialBytes) hash=(hash^byte)*16777619u;
        bool timingOK=frames>=2 && frames<=1000000 && blocks>0 &&
            maxFrames>=2 && maxFrames<=256 &&
            std::uint64_t(blocks)==(std::uint64_t(frames)-1+maxFrames-2)/(maxFrames-1) &&
            duration>0 && std::isfinite(duration);
        // Compare only fields actually consumed by this verified sampler.
        // 0x54 is padding in the observed x64 header, not a duration.
        // Native and serialized padding need not match.
        for(unsigned off=0x38;off<=0x50;off+=4) {
            std::uint32_t n=0;
            const bool read=ReadValue(current.animation+off,n);
            const auto raw=ale::PackU32(pa+off);
            if(!read||n!=raw) timingOK=false;
            std::ostringstream msg;
            msg<<"HKX timing +0x"<<std::hex<<off<<" native=0x"<<n<<" private=0x"<<raw<<std::dec;
            if(off>=0x48) {
                float v=0;std::memcpy(&v,&raw,4);msg<<" float="<<v;
            }
            Log(msg.str());
        }
        float blockDuration=0,blockInverse=0,frameDuration=0;
        std::memcpy(&blockDuration,pa+0x48,4);
        std::memcpy(&blockInverse,pa+0x4c,4);
        std::memcpy(&frameDuration,pa+0x50,4);
        timingOK=timingOK && ale::SplineTimingValid(frames,blocks,maxFrames,duration,
            blockDuration,blockInverse,frameDuration);
        // C322C0+230..245 adds both offsets to payload base:
        // data + blockOffsets[i] + floatBlockOffsets[i].
        bool floatBounds=valid;
        if(valid) {
            const auto* bo=privateData.bytes.data()+blockEdge->second;
            const auto* fo=privateData.bytes.data()+floatEdge->second;
            for(std::uint32_t i=0;i<blocks;++i) {
                const auto begin=ale::PackU32(bo+4*i);
                const auto end=i+1<blocks?ale::PackU32(bo+4*(i+1)):dataSize;
                const auto fp=ale::PackU32(fo+4*i);
                const bool ok=ale::SplineBlockValid(begin,end,dataSize,mask,tracks,floatTracks,fp);
                floatBounds=floatBounds&&ok;
                Log("HKX block "+std::to_string(i)+" start="+std::to_string(begin)+
                    " end="+std::to_string(end)+" floatRelative="+std::to_string(fp)+
                    " floatAbsolute="+std::to_string(std::uint64_t(begin)+fp)+" valid="+std::to_string(ok));
            }
        }
        // Run independent storage tests even when native sampler is gated.
        // A second relocation must have the same data and edges but its own
        // addresses; release/recreate must not rely on the native lease.
        auto secondPrivate=ale::RelocatePack(data,parsed);
        bool distinct=secondPrivate.linked && secondPrivate.edges==privateData.edges &&
            secondPrivate.bytes.data()!=privateData.bytes.data() &&
            secondPrivate.binding==privateData.binding && secondPrivate.animation==privateData.animation;
        if(distinct) for(const auto& [from,to]:secondPrivate.edges) {
            std::uintptr_t ptr=0;std::memcpy(&ptr,secondPrivate.bytes.data()+from,8);
            if(ptr!=reinterpret_cast<std::uintptr_t>(secondPrivate.bytes.data()+to)) {distinct=false;break;}
        }
        Log("HKX independent stage 32: "+std::string(distinct?"PASS":"INCONCLUSIVE")+
            " two independently owned relocated buffers; not active Havok objects");
        // Retain a second private allocation through this probe and test
        // move ownership without relocating any pointed-to bytes.
        const auto address=secondPrivate.bytes.data();
        auto moved=std::move(secondPrivate);
        bool movedOK=distinct && moved.bytes.data()==address;
        if(movedOK) for(const auto& [from,to]:moved.edges) {
            std::uintptr_t ptr=0;std::memcpy(&ptr,moved.bytes.data()+from,8);
            if(ptr!=reinterpret_cast<std::uintptr_t>(moved.bytes.data()+to)) {movedOK=false;break;}
        }
        Log("HKX independent stage 33: "+std::string(movedOK?"PASS":"INCONCLUSIVE")+
            " private storage move preserves pointer graph; no native refcount claim");
        const bool eligible=codeOK && hash==0x80b6a004u && arraysMatch && valid &&
            timingOK && floatBounds && (type==3 || type==5) && tracks>0 && tracks<=4096 && floatTracks<=4096;
        // Type 3 and 5 both observed with the exact same native spline
        // vtable, verified sampler body, and matching serialized layout.
        Log("HKX binding stage 59: "+std::string(eligible?"PASS":"SKIP")+
            " type="+std::to_string(type)+" tracks="+std::to_string(tracks)+
            " floats="+std::to_string(floatTracks)+" exact spline ABI gate");
        Log("HKX full-track stage 30: "+std::string(eligible?"PASS":"SKIP")+
            " code="+std::to_string(codeOK)+" partialHash="+std::to_string(hash)+
            " timing="+std::to_string(timingOK)+" floatBounds="+std::to_string(floatBounds)+
            " arrays="+std::to_string(arraysMatch)+"; exact-build native probe gate");
        if(!eligible) return;
        ale::BindingObservation checked{};
        LoaderBindingSnapshot(probeCharacter,CurrentProbeStorage().index,&checked);
        if(checked.state!=ale::Residency::resident || checked.set!=current.set ||
            checked.wrapper!=current.wrapper || checked.binding!=current.binding ||
            checked.animation!=current.animation) {
            Log("HKX full-track stage 31: SKIP native identity changed"); return;
        }
        // Native object only. No fabricated vtables, private objects,
        // graph changes, or individual-track sampling. Guard regions are
        // checked after calls; they cannot prevent all native faults.
        static_assert(sizeof(RE::hkQsTransform)==0x30);
        struct alignas(16) PoseSlot { RE::hkQsTransform value; };
        static_assert(sizeof(PoseSlot)==0x30);
        std::vector<PoseSlot> poseA(tracks+2),poseB(tracks+2),poseC(tracks+2);
        std::vector<float> floatA(floatTracks+8),floatB(floatTracks+8),floatC(floatTracks+8);
        constexpr unsigned char guard=0xa5;
        auto initPose=[&](auto& v) {
            std::memset(&v.front(),guard,sizeof(PoseSlot));
            std::memset(&v.back(),guard,sizeof(PoseSlot));
            for(std::size_t i=1;i+1<v.size();++i)
                std::memset(&v[i],0xff,sizeof(PoseSlot));
        };
        auto initFloat=[&](auto& v) {std::memset(v.data(),guard,v.size()*sizeof(float));
            for(std::size_t i=4;i+4<v.size();++i) v[i]=std::numeric_limits<float>::quiet_NaN();};
        initPose(poseA);initPose(poseB);initPose(poseC);
        initFloat(floatA);initFloat(floatB);initFloat(floatC);
        if(reinterpret_cast<std::uintptr_t>(&poseA[1])%16 ||
            reinterpret_cast<std::uintptr_t>(&poseB[1])%16 ||
            reinterpret_cast<std::uintptr_t>(&poseC[1])%16) {
            Log("HKX full-track stage 31: SKIP output alignment");return;
        }
        auto guardOK=[&](const void* address,std::size_t size) {
            const auto* begin=static_cast<const unsigned char*>(address);
            return std::all_of(begin,begin+size,[&](unsigned char b){return b==guard;});
        };
        auto intact=[&](const auto& p,const auto& f) {
            return guardOK(&p.front(),sizeof(PoseSlot)) &&
                guardOK(&p.back(),sizeof(PoseSlot)) &&
                guardOK(f.data(),4*sizeof(float)) &&
                guardOK(f.data()+f.size()-4,4*sizeof(float));
        };
        const auto* anim=reinterpret_cast<const RE::hkaAnimation*>(current.animation);
        const float t=duration*0.25f;
        Log("HKX full-track stage 31: BEGIN native full sampling time="+std::to_string(t));
        anim->SampleTracks(t,&poseA[1].value,floatA.data()+4,nullptr);
        if(!intact(poseA,floatA)){Log("HKX full-track stage 31: FAIL output guard");return;}
        anim->SampleTracks(t,&poseB[1].value,floatB.data()+4,nullptr);
        if(!intact(poseB,floatB)){Log("HKX full-track stage 31: FAIL repeat guard");return;}
        anim->SampleTracks(duration*0.75f,&poseC[1].value,floatC.data()+4,nullptr);
        if(!intact(poseC,floatC)){Log("HKX full-track stage 31: FAIL later guard");return;}
        bool finite=true,repeat=true; float maxDelta=0;
        for(std::size_t i=1;i<=tracks;++i) {
            std::array<float,12> x{},y{},z{};
            std::memcpy(x.data(),&poseA[i],48);std::memcpy(y.data(),&poseB[i],48);
            std::memcpy(z.data(),&poseC[i],48);
            for(unsigned lane=0;lane<12;++lane) {
                if(lane==3||lane==11) continue;
                finite=finite&&std::isfinite(x[lane])&&std::isfinite(y[lane])&&std::isfinite(z[lane]);
                repeat=repeat&&std::abs(x[lane]-y[lane])<0.00001f;
                maxDelta=std::max(maxDelta,std::abs(x[lane]-z[lane]));
            }
        }
        for(std::size_t i=4;i<4+floatTracks;++i) {
            finite=finite&&std::isfinite(floatA[i])&&std::isfinite(floatB[i])&&std::isfinite(floatC[i]);
            repeat=repeat&&std::abs(floatA[i]-floatB[i])<0.00001f;
        }
        Log("HKX full-track stage 31: "+std::string(finite&&repeat?"PASS":"INCONCLUSIVE")+
            " native transforms="+std::to_string(tracks)+" floats="+std::to_string(floatTracks)+
            " finite="+std::to_string(finite)+" repeat="+std::to_string(repeat)+
            " guards=1 maxDelta="+std::to_string(maxDelta));
        if(!finite||!repeat) return;
        // Reuse the same output allocations at more interior sample times,
        // including both sides of each actual block boundary. Limit the
        // additional calls to twelve, regardless of animation length.
        std::vector<float> times{duration*0.01f,duration*0.5f,duration*0.99f};
        for(std::uint32_t i=1;i<blocks && times.size()+2<=12;++i) {
            const float boundary=float(i)*float(maxFrames-1)*frameDuration;
            const float eps=frameDuration*0.25f;
            if(boundary-eps>0 && boundary+eps<duration) {
                times.push_back(boundary-eps);times.push_back(boundary+eps);
            }
        }
        bool gridOK=true,rotOK=true;
        float maxQuatError=0;
        std::size_t sampled=0;
        const auto checkPose=[&](const auto& pose,const auto& floats) {
            if(!intact(pose,floats))return false;
            bool good=true;
            for(std::size_t i=1;i<=tracks;++i) {
                std::array<float,12> v{};std::memcpy(v.data(),&pose[i],48);
                for(unsigned lane=0;lane<12;++lane)
                    if(lane!=3 && lane!=11 && !std::isfinite(v[lane]))good=false;
                const float norm=v[4]*v[4]+v[5]*v[5]+v[6]*v[6]+v[7]*v[7];
                if(!std::isfinite(norm))rotOK=false;
                else {
                    maxQuatError=std::max(maxQuatError,std::abs(norm-1.0f));
                    if(std::abs(norm-1.0f)>0.05f)rotOK=false;
                }
            }
            for(std::size_t i=4;i<4+floatTracks;++i)
                if(!std::isfinite(floats[i]))good=false;
            return good;
        };
        // Compare the existing, guarded native outputs to the portable
        // decoder of the same already byte-compared source. No extra native
        // sampling calls, engine writes, or native object construction.
        std::optional<ale::SplineClip> portable;
        ale::ObservedPoseComparison comparison;
        try {portable=ale::ReadSplineClip(privateData,parsed);}
        catch(const std::exception&){portable.reset();}
        bool comparisonOK=bool(portable);
        auto observe=[&](float when,const auto& pose,const auto& floats){
            if(!comparisonOK)return;
            try{
                std::vector<ale::SampledTransformLanes> lanes(tracks);
                for(std::size_t i=0;i<tracks;++i)
                    std::memcpy(lanes[i].data(),&pose[i+1].value,48);
                comparisonOK=comparison.observe(*portable,when,lanes,
                    std::span<const float>(floats.data()+4,floatTracks));
            }catch(const std::exception&){comparisonOK=false;}
        };
        gridOK=checkPose(poseA,floatA)&&checkPose(poseB,floatB)&&checkPose(poseC,floatC);
        if(gridOK&&rotOK){
            observe(t,poseA,floatA);
            observe(duration*0.75f,poseC,floatC);
        }
        for(float when:times) {
            if(!gridOK)break;
            initPose(poseC);initFloat(floatC);
            Log("HKX native sample grid: BEGIN time="+std::to_string(when));
            anim->SampleTracks(when,&poseC[1].value,floatC.data()+4,nullptr);
            gridOK=checkPose(poseC,floatC);++sampled;
            if(gridOK&&rotOK)observe(when,poseC,floatC);
        }
        if(comparisonOK&&gridOK&&rotOK&&comparison.complete(times.size()+2)){
            const auto& p=comparison.result();
            // Exploratory thresholds, not established Havok acceptance
            // tolerances. Report actual errors even when outside them.
            const bool close=ale::WithinObservedPoseTolerance(p);
            std::ostringstream summary;
            summary<<std::setprecision(10)<<"HKX live stage 176: "<<(close?"PASS":"INCONCLUSIVE")
                <<" native/portable observed samples="<<p.frames
                <<" tracks="<<p.tracks<<" floats="<<p.floatTracks;
            auto peak=[&](const char* name,const ale::PoseErrorPeak& e){
                summary<<" "<<name<<"="<<e.value<<" time="<<comparison.times()[e.frame]<<" track="<<e.track;
            };
            peak("translation",p.translation);peak("rotationDegrees",p.rotationDegrees);
            peak("scale",p.scale);peak("float",p.floats);
            summary<<"; exploratory tolerances .01/.1/.001/.001; sampled poses only, no native publication";
            Log(summary.str());
        }else Log("HKX live stage 176: SKIP incomplete/unsupported portable comparison; native probe unchanged");
        Log("HKX full-track stage 34: "+std::string(gridOK?"PASS":"INCONCLUSIVE")+
            " additional samples="+std::to_string(sampled)+"/"+std::to_string(times.size()));
        Log("HKX full-track stage 35: "+std::string(gridOK&&rotOK?"PASS":"INCONCLUSIVE")+
            " quaternion norm squared max error="+std::to_string(maxQuatError)+
            "; numerical plausibility only");
        // A narrowly scoped ABI view for the already verified sampler,
        // not a general-purpose Havok object. No constructors/destructors,
        // refcount operations, publication or graph insertion.
        if(!gridOK||!rotOK||!movedOK) {
            Log("HKX independent stage 36: SKIP previous checks");return;
        }
        // Only the sampler-consumed scalar fields and arrays are copied.
        // The partial routine calls vtable slot 8 for the frame getter.
        // All other virtual methods deliberately remain unavailable.
        struct alignas(16) SplineView { std::array<unsigned char,0xb0> bytes{}; };
        std::array<std::uintptr_t,9> sampleVT{};
        sampleVT[8]=frameCount;
        auto prepare=[&](SplineView& view,const ale::PackRelocated& pack) {
            if(!pack.linked||pack.animation!=privateData.animation||
                pack.bytes.size()<pack.animation+0xb0)return false;
            const auto* src=pack.bytes.data()+pack.animation;
            std::memcpy(view.bytes.data()+0x10,src+0x10,0x10);
            std::memcpy(view.bytes.data()+0x38,src+0x38,0x1c);
            const auto vt=reinterpret_cast<std::uintptr_t>(sampleVT.data());
            std::memcpy(view.bytes.data(),&vt,8);
            for(unsigned off:std::array<unsigned,3>{0x58,0x68,0x98}) {
                const auto edge=pack.edges.find(pack.animation+off);
                if(edge==pack.edges.end())return false;
                const auto count=ale::PackU32(src+off+8);
                const auto stride=off==0x98?1u:4u;
                if(!count||!privateRange(edge->second,std::size_t(count)*stride))return false;
                const auto ptr=reinterpret_cast<std::uintptr_t>(pack.bytes.data()+edge->second);
                // Native decoder reads SIMD-aligned block data. Reject
                // unexpected alignment rather than assuming vector layout.
                if(ptr%(off==0x98?16:4))return false;
                std::memcpy(view.bytes.data()+off,&ptr,8);
                std::memcpy(view.bytes.data()+off+8,&count,4);
                const std::uint32_t capacity=count|0x80000000u;
                std::memcpy(view.bytes.data()+off+12,&capacity,4);
            }
            return true;
        };
        SplineView viewA{},viewB{};
        const bool prepared=prepare(viewA,privateData)&&prepare(viewB,moved);
        Log("HKX independent stage 36: "+std::string(prepared?"PASS":"SKIP")+
            " bounded sampler ABI views; no Havok object finishing");
        // Audit the omitted fields and finish records for the real object
        // milestone. Do not invoke unknown constructor/destructor ABI.
        for(const auto& object:parsed.objects)
            Log("HKX finish inventory: "+object.name+" offset="+std::to_string(object.offset));
        Log("HKX independent stage 37: SKIP full object finishing ABI not established; sampler-only experiment");
        if(!prepared)return;
        std::uintptr_t payloadA=0,payloadB=0;
        std::memcpy(&payloadA,viewA.bytes.data()+0x98,8);
        std::memcpy(&payloadB,viewB.bytes.data()+0x98,8);
        const bool isolated=payloadA!=payloadB && payloadA && payloadB &&
            payloadA>=reinterpret_cast<std::uintptr_t>(privateData.bytes.data()) &&
            payloadB>=reinterpret_cast<std::uintptr_t>(moved.bytes.data());
        Log("HKX independent stage 38: "+std::string(isolated?"PASS":"SKIP")+
            " distinct private decoder payloads");
        if(!isolated)return;
        // The partial routine ABI is confirmed by the full wrapper:
        // this, time, transformCount, transformOut, floatCount, floatOut, cache.
        // Direct call avoids dispatching an uninitialized full Havok object.
        using PartialFn=void(*)(const void*,float,std::int32_t,RE::hkQsTransform*,
            std::int32_t,float*,void*);
        const auto partial=reinterpret_cast<PartialFn>(partialSampler);
        const auto beforeA=viewA.bytes,beforeB=viewB.bytes;
        auto equalPose=[&](const auto& lhs,const auto& lf,const auto& rhs,const auto& rf) {
            if(!intact(lhs,lf)||!intact(rhs,rf))return false;
            for(std::size_t i=1;i<=tracks;++i) {
                std::array<float,12> a{},b{};
                std::memcpy(a.data(),&lhs[i],48);std::memcpy(b.data(),&rhs[i],48);
                for(unsigned lane=0;lane<12;++lane) {
                    if(lane==3||lane==11)continue;
                    if(!std::isfinite(a[lane])||!std::isfinite(b[lane])||
                        std::abs(a[lane]-b[lane])>0.00001f)return false;
                }
            }
            for(std::size_t i=4;i<4+floatTracks;++i)
                if(!std::isfinite(lf[i])||!std::isfinite(rf[i])||
                    std::abs(lf[i]-rf[i])>0.00001f)return false;
            return true;
        };
        // Capture new native reference at every compared time. Use two
        // separate private buffers in alternating calls, not concurrent
        // worker threads. Stop at the first mismatch.
        times.insert(times.begin(),t);
        bool equivalent=true,alternating=true;
        std::size_t comparisons=0;
        for(float when:times) {
            initPose(poseA);initFloat(floatA);
            initPose(poseB);initFloat(floatB);
            initPose(poseC);initFloat(floatC);
            anim->SampleTracks(when,&poseA[1].value,floatA.data()+4,nullptr);
            if(!intact(poseA,floatA)){equivalent=false;break;}
            Log("HKX independent stage 39: BEGIN sampler-only view A time="+std::to_string(when));
            partial(viewA.bytes.data(),when,static_cast<std::int32_t>(tracks),
                &poseB[1].value,static_cast<std::int32_t>(floatTracks),floatB.data()+4,nullptr);
            if(!equalPose(poseA,floatA,poseB,floatB)){equivalent=false;break;}
            Log("HKX independent stage 41: BEGIN sampler-only view B time="+std::to_string(when));
            partial(viewB.bytes.data(),when,static_cast<std::int32_t>(tracks),
                &poseC[1].value,static_cast<std::int32_t>(floatTracks),floatC.data()+4,nullptr);
            if(!equalPose(poseA,floatA,poseC,floatC)){alternating=false;break;}
            ++comparisons;
        }
        const bool all=equivalent&&alternating&&comparisons==times.size();
        Log("HKX independent stage 39: "+std::string(comparisons?"PASS":"INCONCLUSIVE")+
            " sampler-only ABI execution; not native object construction");
        Log("HKX independent stage 40: "+std::string(all?"PASS":"INCONCLUSIVE")+
            " native/private pose comparisons="+std::to_string(comparisons)+"/"+std::to_string(times.size()));
        Log("HKX independent stage 41: "+std::string(all?"PASS":"INCONCLUSIVE")+
            " alternating distinct private inputs; no concurrent thread claim");
        const bool unchanged=viewA.bytes==beforeA&&viewB.bytes==beforeB;
        // Explicitly invalidate B before releasing its private backing.
        // A is still independently owned. No engine destructor is called.
        viewB.bytes.fill(0);
        moved=ale::PackRelocated{};
        bool cleanup=unchanged&&all;
        if(cleanup) {
            initPose(poseA);initFloat(floatA);initPose(poseB);initFloat(floatB);
            anim->SampleTracks(t,&poseA[1].value,floatA.data()+4,nullptr);
            Log("HKX independent stage 42: BEGIN surviving view A after B release");
            partial(viewA.bytes.data(),t,static_cast<std::int32_t>(tracks),
                &poseB[1].value,static_cast<std::int32_t>(floatTracks),floatB.data()+4,nullptr);
            cleanup=equalPose(poseA,floatA,poseB,floatB)&&viewA.bytes==beforeA;
        }
        viewA.bytes.fill(0);
        Log("HKX independent stage 42: "+std::string(cleanup?"PASS":"INCONCLUSIVE")+
            " private storage cleanup and surviving decoder; no native object lifetime proof");
        Log("HKX sampling stage 26: "+std::string(all&&cleanup?"PASS":"INCONCLUSIVE")+
            " independent compressed payload sampling via restricted ABI view; not playable Havok object");
        if(!all||!cleanup)return;
        // Capture a fresh independent pack, own its relocated bytes and
        // construct a view whose vtable and arrays remain valid after return.
        auto retained=std::make_shared<IndependentPayload>();
        retained->pack=ale::RelocatePack(data,parsed);
        SplineView persistent{};
        if(!prepare(persistent,retained->pack)){
            Log("HKX independent stage 45: SKIP persistent view preparation");return;
        }
        retained->view=persistent.bytes;
        retained->vt[8]=frameCount;
        const auto ownVT=reinterpret_cast<std::uintptr_t>(retained->vt.data());
        std::memcpy(retained->view.data(),&ownVT,8);
        // Native animation virtual inventory; only executable addresses
        // within SkyrimSE.exe are captured. Do not infer unknown signatures.
        static bool animationVirtualsCaptured=false;
        if(!animationVirtualsCaptured){
            animationVirtualsCaptured=true;
            std::uintptr_t nativeVT=0;
            unsigned verified=0;
            if(ReadValue(current.animation,nativeVT)&&nativeVT){
                for(unsigned slot=0;slot<16;++slot){
                    std::uintptr_t fn=0;
                    if(!ReadValue(nativeVT+8*slot,fn)||!ExecutableInModule(fn,exe))break;
                    ++verified;
                    Log("HKX animation virtual slot="+std::to_string(slot)+" RVA="+std::to_string(fn-base));
                    if(slot>=9&&slot<16)SnapshotLoaderEntry(fn,"native animation virtual candidate "+std::to_string(slot));
                }
            }
            Log("HKX live stage 93: "+std::string(verified>=9?"PASS":"INCONCLUSIVE")+
                " executable virtual candidates="+std::to_string(verified)+"; unknown slots not invoked");
        }
        // Serialized root-motion and annotation metadata inventory. The
        // actual animation layout has extractedMotion at +0x20 and the
        // annotation hkArray at +0x28. Do not copy native pointers.
        std::uintptr_t nativeMotion=0,nativeAnnotations=0;
        std::uint32_t annotationCount=0;
        const bool motionRead=ReadValue(current.animation+0x20,nativeMotion);
        const bool motionFixup=retained->pack.edges.contains(retained->pack.animation+0x20);
        Log("HKX live stage 94: "+std::string(motionRead&&(bool(nativeMotion)==motionFixup)?"PASS":"INCONCLUSIVE")+
            " root motion presence only; native="+std::to_string(bool(nativeMotion))+
            " privateFixup="+std::to_string(motionFixup)+"; no extracted motion execution");
        const bool annotationRead=ReadValue(current.animation+0x28,nativeAnnotations)&&
            ReadValue(current.animation+0x30,annotationCount);
        const auto privateAnnotations=ale::PackU32(retained->pack.bytes.data()+retained->pack.animation+0x30);
        Log("HKX live stage 95: "+std::string(annotationRead&&annotationCount==privateAnnotations?"PASS":"INCONCLUSIVE")+
            " annotation track counts native="+std::to_string(annotationCount)+" private="+
            std::to_string(privateAnnotations)+"; no event playback");
        // hkaAnnotationTrack sizeof 0x18, Annotation sizeof 0x10
        // (CommonLibSSE-NG v3.7.0). Compare bounded track arrays and
        // serialized strings using resolved file offsets, not native pointers.
        const auto& pack=retained->pack;
        auto range=[&](std::size_t off,std::size_t n){
            return off<=pack.bytes.size()&&n<=pack.bytes.size()-off;
        };
        auto stringEqual=[&](std::uintptr_t ptr,std::size_t field){
            const auto edge=pack.edges.find(field);
            if(!ptr)return edge==pack.edges.end();
            if(edge==pack.edges.end())return false;
            std::string nativeText;
            if(!ReadSmallString(ptr&~std::uintptr_t{1},nativeText))return false;
            const auto off=edge->second;
            return nativeText.size()<256&&range(off,nativeText.size()+1)&&
                pack.bytes[off+nativeText.size()]==0&&
                std::memcmp(pack.bytes.data()+off,nativeText.data(),nativeText.size())==0;
        };
        bool annotationsOK=annotationRead&&annotationCount==privateAnnotations&&annotationCount<=4096;
        unsigned annotationRecordsCompared=0;
        const auto tracksEdge=pack.edges.find(pack.animation+0x28);
        if(annotationsOK&&annotationCount){
            annotationsOK=nativeAnnotations&&tracksEdge!=pack.edges.end()&&
                range(tracksEdge->second,std::size_t(annotationCount)*0x18);
            for(unsigned k=0;annotationsOK&&k<annotationCount;++k){
                const auto off=tracksEdge->second+std::size_t(k)*0x18;
                const auto addr=nativeAnnotations+std::size_t(k)*0x18;
                std::uintptr_t namePtr=0,entries=0;std::uint32_t count=0;
                annotationsOK=ReadValue(addr,namePtr)&&ReadValue(addr+8,entries)&&
                    ReadValue(addr+0x10,count)&&count==ale::PackU32(pack.bytes.data()+off+0x10)&&
                    count<=4096&&annotationRecordsCompared+count<=8192&&stringEqual(namePtr,off);
                const auto edge=pack.edges.find(off+8);
                if(annotationsOK&&count){
                    annotationsOK=entries&&edge!=pack.edges.end()&&range(edge->second,std::size_t(count)*16);
                    for(unsigned j=0;annotationsOK&&j<count;++j){
                        const auto file=edge->second+std::size_t(j)*16;
                        const auto native=entries+std::size_t(j)*16;
                        float nt=0,ft=0;std::uintptr_t txt=0;
                        std::memcpy(&ft,pack.bytes.data()+file,4);
                        annotationsOK=ReadValue(native,nt)&&ReadValue(native+8,txt)&&
                            std::isfinite(nt)&&nt==ft&&stringEqual(txt,file+8);
                        if(annotationsOK){
                            std::string annotationText;
                            annotationsOK=txt&&ReadSmallString(txt&~std::uintptr_t{1},annotationText);
                            if(annotationsOK){
                                retained->annotations.push_back({k,nt,std::move(annotationText)});
                                ++annotationRecordsCompared;
                            }
                        }
                    }
                }
            }
        }
        Log("HKX live stage 102: "+std::string(!annotationRecordsCompared&&annotationsOK?"SKIP":annotationsOK?"PASS":"INCONCLUSIVE")+
            " annotation records compared="+std::to_string(annotationRecordsCompared)+"; metadata only, no dispatch");
        // Query count only: slot 14 is a leaf function whose exact 0x114
        // bytes were captured in the v0.9.1 runtime. It reads duration,
        // track array, annotation counts and timestamps; never emits events.
        std::uintptr_t av=0,query=0;
        retained->annotationReady=annotationsOK&&ReadValue(current.animation,av)&&av&&
            ReadValue(av+14*8,query)&&query==base+0xc2f250&&ControlCodeMatches(query,0x114,0xbdec8984u);
        if(retained->annotationReady){
            using Query=std::uint32_t(*)(const void*,float,float);
            retained->annotationQuery=query;
            for(unsigned w=0;w<4;++w)
                retained->annotationBaseline[w]=reinterpret_cast<Query>(query)(reinterpret_cast<const void*>(current.animation),
                    duration*float(w)*0.25f,duration*0.25f);
        }
        Log("HKX live stage 105: "+std::string(annotationsOK?"PASS":"INCONCLUSIVE")+
            " owned annotation records="+std::to_string(retained->annotations.size()));
        const auto motionEdge=pack.edges.find(pack.animation+0x20);
        if(nativeMotion&&motionEdge!=pack.edges.end()){
            std::uintptr_t motionVT=0;
            const bool read=ReadValue(nativeMotion,motionVT)&&motionVT&&range(motionEdge->second,16);
            Log("HKX live stage 103: "+std::string(read?"OBSERVED":"INCONCLUSIVE")+
                " nonempty root motion object; sampler ABI not invoked");
            if(read){
                for(unsigned j=0;j<5;++j){
                    std::uintptr_t fn=0;
                    if(ReadValue(motionVT+j*8,fn)&&ExecutableInModule(fn,exe)){
                        retained->motionVirtuals[j]=fn;
                        if(j==4)SnapshotLoaderEntry(fn,"native extracted motion delta candidate");
                    }
                }
                // Slot 3 disassembly reads +0x10..+0x2f basis, duration
                // +0x30, samples pointer +0x38, count +0x40. Copy only
                // matching data, not the native object/vptr.
                const auto off=motionEdge->second;
                const auto edge=pack.edges.find(off+0x38);
                std::uintptr_t samples=0;std::uint32_t count=0;
                float motionDuration=0,serializedDuration=0;
                std::array<unsigned char,32> basis{};
                bool rootOK=range(off,0x48)&&edge!=pack.edges.end()&&
                    ReadValue(nativeMotion+0x38,samples)&&ReadValue(nativeMotion+0x40,count)&&
                    ReadValue(nativeMotion+0x30,motionDuration)&&ReadValue(nativeMotion+0x10,basis)&&
                    samples&&count>=2&&count<=1000000&&range(edge->second,std::size_t(count)*16)&&
                    count==ale::PackU32(pack.bytes.data()+off+0x40)&&
                    std::memcmp(basis.data(),pack.bytes.data()+off+0x10,32)==0;
                if(rootOK){
                    std::memcpy(&serializedDuration,pack.bytes.data()+off+0x30,4);
                    rootOK=std::isfinite(motionDuration)&&motionDuration>0&&motionDuration==serializedDuration;
                }
                if(rootOK){
                    retained->motionSamples.resize(count);
                    SIZE_T got=0;
                    rootOK=::ReadProcessMemory(::GetCurrentProcess(),reinterpret_cast<const void*>(samples),
                        retained->motionSamples.data(),std::size_t(count)*16,&got)&&got==std::size_t(count)*16&&
                        std::memcmp(retained->motionSamples.data(),pack.bytes.data()+edge->second,std::size_t(count)*16)==0;
                    for(const auto& sample:retained->motionSamples)for(float v:sample)rootOK=rootOK&&std::isfinite(v);
                }
                if(rootOK){
                    std::memcpy(retained->motionView.data()+0x10,pack.bytes.data()+off+0x10,0x28);
                    const auto data=reinterpret_cast<std::uintptr_t>(retained->motionSamples.data());
                    std::memcpy(retained->motionView.data()+0x38,&data,8);
                    std::memcpy(retained->motionView.data()+0x40,&count,4);
                    const std::uint32_t cap=count|0x80000000u;
                    std::memcpy(retained->motionView.data()+0x44,&cap,4);
                }else retained->motionSamples.clear();
                Log("HKX live stage 114: "+std::string(rootOK?"PASS":"INCONCLUSIVE")+
                    " independent root motion samples="+std::to_string(retained->motionSamples.size())+
                    "; no object finishing");
                if(rootOK&&retained->motionVirtuals[3]){
                    const auto sampler=retained->motionVirtuals[3];
                    const bool samplerCode=sampler==base+0xc36b60&&ControlCodeMatches(sampler,209,0x9e1d1ce7u);
                    Log("HKX live stage 129: "+std::string(samplerCode?"OBSERVED":"INCONCLUSIVE")+" exact sampler fingerprint; helper not verified");
                    if(samplerCode){
                        std::int32_t displacement=0;
                        if(ReadValue(sampler+0xbc,displacement)){
                            const auto helper=sampler+0xc0+static_cast<std::intptr_t>(displacement);
                            if(ExecutableInModule(helper,exe)){
                                SnapshotLoaderEntry(helper,"native root motion rotation helper");
                                constexpr std::array<unsigned char,5> callA{0xe8,0x10,0x2d,0xab,0x00};
                                constexpr std::array<unsigned char,5> callB{0xe8,0xf8,0x2c,0xab,0x00};
                                std::array<unsigned char,5> a{},b{};
                                if(helper==base+0xa8a300&&ReadValue(helper+0x23,a)&&ReadValue(helper+0x35,b)&&a==callA&&b==callB){
                                    SnapshotLoaderEntry(helper+0x28+0xab2d10,"root motion trigonometric candidate A");
                                    SnapshotLoaderEntry(helper+0x3a+0xab2cf8,"root motion trigonometric candidate B");
                                }
                            }
                        }
                    }
                    SnapshotLoaderEntry(sampler,"native extracted motion sampler full prefix");
                    // Existing log captured only the first 0x400 bytes of the
                    // >0x800-byte delta routine. Do not execute the incomplete
                    // fingerprint; capture the next two bounded ranges.
                    if(retained->motionVirtuals[4]){
                        SnapshotLoaderEntry(retained->motionVirtuals[4]+0x400,"native extracted motion delta continuation 400");
                        SnapshotLoaderEntry(retained->motionVirtuals[4]+0x800,"native extracted motion delta continuation 800");
                    }
                }
                Log("HKX live stages 142-143: SKIP transitive rotation helper ABI unverified");
            }
        }else Log("HKX live stage 103: SKIP no matching nonempty root motion object");
        retained->partial=partialSampler;retained->tracks=tracks;retained->floats=floatTracks;
        retained->time=t;retained->name=path;
        retained->digest=PayloadDigest(retained->pack.bytes);
        // poseA is the native baseline at t from stage 42.
        for(std::size_t i=1;i<=tracks;++i){
            std::array<float,12> a{};std::memcpy(a.data(),&poseA[i],48);
            for(unsigned k=0;k<12;++k)if(k!=3&&k!=11)retained->expected.push_back(a[k]);
        }
        for(std::size_t i=4;i<4+floatTracks;++i)retained->expected.push_back(floatA[i]);
        const auto id=IndependentProbeID();
        const bool inserted=independentRegistry.insert(independentGeneration,id,retained);
        Log("HKX independent stage 45: "+std::string(inserted?"PASS":"INCONCLUSIVE")+
            " persistent registry entries="+std::to_string(independentRegistry.size()));
        const bool resolved=inserted&&independentRegistry.acquire(independentGeneration,id)==retained&&
            !independentRegistry.acquire(independentGeneration,static_cast<std::uint16_t>(id))&&
            !independentRegistry.acquire(independentGeneration+1,id);
        Log("HKX independent stage 46: "+std::string(resolved?"PASS":"INCONCLUSIVE")+
            " extendedID="+std::to_string(id)+" privateBytes="+std::to_string(retained->pack.bytes.size()));
        // Native binding/wrapper audit only. Serialized binding is not
        // initialized and cannot be published or reference-counted.
        std::array<unsigned char,0x48> bindingHeader{};
        std::array<unsigned char,0x30> wrapperHeader{};
        const bool bindingRead=ReadValue(current.binding,bindingHeader);
        const bool wrapperRead=ReadValue(current.wrapper,wrapperHeader);
        auto dump=[&](const auto& bytes){
            std::ostringstream out;
            for(auto byte:bytes)out<<std::hex<<std::setw(2)<<std::setfill('0')<<unsigned(byte)<<" ";
            return out.str();
        };
        Log("HKX independent stage 48: "+std::string(bindingRead&&wrapperRead?"PASS":"INCONCLUSIVE")+
            " layout capture only; native binding="+(bindingRead?dump(bindingHeader):"unreadable")+
            " wrapper="+(wrapperRead?dump(wrapperHeader):"unreadable"));
        Log("HKX independent stage 49: "+std::string(VerifyNativeReader()&&resolved?"PASS":"INCONCLUSIVE")+
            " native reader verified and private registry lookup available; NOT connected to native graph");
        // Confirm only the native fields actually observed and consumed.
        std::uintptr_t nativeLink=0,nativeAnimation=0;
        std::uint16_t bindingFlags=0,wrapperFlags=0;
        std::int16_t bindingRefs=0,wrapperRefs=0;
        std::memcpy(&nativeLink,wrapperHeader.data()+0x10,8);
        std::memcpy(&nativeAnimation,bindingHeader.data()+0x18,8);
        std::memcpy(&bindingFlags,bindingHeader.data()+8,2);
        std::memcpy(&bindingRefs,bindingHeader.data()+10,2);
        std::memcpy(&wrapperFlags,wrapperHeader.data()+8,2);
        std::memcpy(&wrapperRefs,wrapperHeader.data()+10,2);
        const bool layoutOK=bindingRead&&wrapperRead&&nativeLink==current.binding&&
            nativeAnimation==current.animation;
        Log("HKX binding stage 51: "+std::string(layoutOK?"PASS":"INCONCLUSIVE")+
            " wrapper+0x10 -> binding; binding+0x18 -> animation");
        Log("HKX binding stage 52: SKIP native ownership ABI unproven; binding flags="+
            std::to_string(bindingFlags)+" refs="+std::to_string(bindingRefs)+
            " wrapper flags="+std::to_string(wrapperFlags)+" refs="+std::to_string(wrapperRefs));
        if(!layoutOK||!resolved)return;
        // Copy only serialized mapping data, never copy native object
        // headers or unknown wrapper links. All pointers target owned bytes.
        const auto* src=retained->pack.bytes.data()+retained->pack.binding;
        const auto putPtr=[&](std::size_t field,std::uintptr_t pointer){
            std::memcpy(retained->bindingView.data()+field,&pointer,8);
        };
        bool maps=true;
        ale::SplinePoseBinding observedBinding;
        observedBinding.transforms=tracks;observedBinding.floats=floatTracks;
        observedBinding.blend=bindingHeader[0x40];
        for(unsigned off:std::array<unsigned,2>{0x20,0x30}) {
            const auto count=ale::PackU32(src+off+8);
            const auto edge=retained->pack.edges.find(retained->pack.binding+off);
            std::uintptr_t nativeMap=0;
            std::memcpy(&nativeMap,bindingHeader.data()+off,8);
            if(count>4096||ale::PackU32(bindingHeader.data()+off+8)!=count){maps=false;break;}
            if(!count){if(nativeMap)maps=false;continue;}
            if(edge==retained->pack.edges.end()||!privateRange(edge->second,std::size_t(count)*2)||!nativeMap){
                maps=false;break;
            }
            std::vector<unsigned char> nativeBytes(std::size_t(count)*2);
            SIZE_T copied=0;
            const auto* owned=retained->pack.bytes.data()+edge->second;
            if(!::ReadProcessMemory(::GetCurrentProcess(),reinterpret_cast<const void*>(nativeMap),
                nativeBytes.data(),nativeBytes.size(),&copied)||copied!=nativeBytes.size()||
                !std::equal(nativeBytes.begin(),nativeBytes.end(),owned)){maps=false;break;}
            auto& indices=off==0x20?observedBinding.transformMap:observedBinding.floatMap;
            for(std::size_t i=0;i<count;++i)
                indices.push_back(static_cast<std::uint16_t>(unsigned(nativeBytes[i*2])|
                    (unsigned(nativeBytes[i*2+1])<<8)));
            putPtr(off,reinterpret_cast<std::uintptr_t>(owned));
            std::memcpy(retained->bindingView.data()+off+8,&count,4);
            const std::uint32_t capacity=count|0x80000000u;
            std::memcpy(retained->bindingView.data()+off+12,&capacity,4);
        }
        retained->bindingView[0x40]=blend;
        const auto privateAnim=reinterpret_cast<std::uintptr_t>(retained->view.data());
        const auto privateBinding=reinterpret_cast<std::uintptr_t>(retained->bindingView.data());
        putPtr(0x18,privateAnim);
        std::memcpy(retained->wrapperView.data()+0x10,&privateBinding,8);
        retained->bindingReady=maps;
        Log("HKX binding stage 53: "+std::string(maps?"PASS":"INCONCLUSIVE")+
            " private wrapper/binding view and native-equivalent track maps; not engine objects");
        // Verify skeleton name and full mapping metadata without borrowing
        // native pointers. hkStringPtr low bit denotes managed storage.
        std::uintptr_t nativeSkeleton=0;
        std::memcpy(&nativeSkeleton,bindingHeader.data()+0x10,8);
        std::string nativeName,privateName;
        const auto skeletonEdge=retained->pack.edges.find(retained->pack.binding+0x10);
        bool skeletonOK=false;
        if(nativeSkeleton && skeletonEdge!=retained->pack.edges.end()) {
            const auto off=skeletonEdge->second;
            if(privateRange(off,1)) {
                for(std::size_t j=0;j<256&&privateRange(off+j,1);++j) {
                    const auto c=retained->pack.bytes[off+j];
                    if(!c) {
                        skeletonOK=ReadSmallString(nativeSkeleton&~std::uintptr_t{1},nativeName)&&
                            nativeName==privateName;
                        break;
                    }
                    privateName.push_back(static_cast<char>(c));
                }
            }
        } else skeletonOK=!nativeSkeleton&&skeletonEdge==retained->pack.edges.end();
        Log("HKX binding stage 61: "+std::string(maps&&skeletonOK?"PASS":"INCONCLUSIVE")+
            " skeleton="+privateName+" native="+nativeName+" track maps and blend checked");
        // Graph lock is already held by ReleaseLiveProbe's caller. Do
        // not reacquire it or retain native graph/skeleton pointers.
        try{
            ale::BindingObservation stillResident{};
            LoaderBindingSnapshot(probeCharacter,CurrentProbeStorage().index,&stillResident);
            const bool identity=stillResident.state==ale::Residency::resident&&
                stillResident.set==current.set&&stillResident.wrapper==current.wrapper&&
                stillResident.binding==current.binding&&stillResident.animation==current.animation;
            const auto* character=CurrentProbeContext().character;
            if(!maps||!skeletonOK||!identity||!character||
               reinterpret_cast<std::uintptr_t>(character)!=probeCharacter){
                Log("HKX live stage 177: SKIP binding or resident identity not verified");
            }else{
                observedBinding.skeletonName=nativeName;
                const auto source=ale::ReadSplinePoseBinding(retained->pack,parsed);
                const auto* setup=character->setup.get();
                const auto* skeleton=setup?setup->animationSkeleton.get():nullptr;
                std::string reason;
                const auto target=skeleton?CopyGraphSkeleton(*skeleton,reason):std::nullopt;
                if(!source||!target)Log("HKX live stage 177: SKIP serialized binding or current animation skeleton unavailable");
                else{
                    const auto label="resident-probe-"+std::to_string(activeLiveProbe);
                    const auto graph=ObserveGraphLocalPose(*character,*target,label);
                    const auto evidence=ale::InspectResidentBinding(*source,observedBinding,*target,arraysMatch&&match&&identity);
                    if(portable&&(evidence==ale::ResidentBindingEvidence::ExplicitMapCandidate||
                        evidence==ale::ResidentBindingEvidence::OmittedTransformMap))
                        ReportSnapshotAdapter(*portable,*source,*target,graph,true,label);
                    Log("HKX live stage 177: OBSERVED evidence="+std::string(ale::ResidentBindingEvidenceName(evidence))+
                        " tracks="+std::to_string(source->transforms)+
                        " bones="+std::to_string(target->reference.size())+
                        " transformMap="+std::to_string(source->transformMap.size())+
                        " floatMap="+std::to_string(source->floatMap.size())+
                        " floatSlots="+std::to_string(target->floatNames.size())+
                        "; same resident asset only, no effective mapping or native publication claim");
                }
            }
        }catch(const std::exception&){Log("HKX live stage 177: SKIP evidence copy failed");}
        if(!maps)return;
        // Registry lookup supplies an owning handle. A raw wrapper pointer
        // is never returned to the live engine.
        const auto handle=independentRegistry.acquire(independentGeneration,id);
        std::uintptr_t link=0,animationLink=0;
        if(handle&&handle->bindingReady){
            std::memcpy(&link,handle->wrapperView.data()+0x10,8);
            std::memcpy(&animationLink,handle->bindingView.data()+0x18,8);
        }
        const bool chain=handle&&link==privateBinding&&animationLink==privateAnim;
        Log("HKX binding stage 54: "+std::string(chain?"PASS":"INCONCLUSIVE")+
            " extended registry -> owned wrapper -> binding -> decoder view");
        if(!chain)return;
        nativeControlPassed[activeLiveProbe]=ProbeNativeControl(*handle,current.binding,false);
        // Reuse the actual detour's executable core on private arrays only.
        // The real descriptor stays zero; no publication of synthetic objects.
        ale::BindingObservation low{},high{};
        low.wrapper=current.wrapper;
        high.wrapper=reinterpret_cast<std::uintptr_t>(handle->wrapperView.data());
        const bool lookup=ProbeSharedResolver(low,high,id);
        Log("HKX binding stage 55: "+std::string(lookup?"PASS":"INCONCLUSIVE")+
            " private executable core resolved extended wrapper ID="+std::to_string(id));
        // Scope identity uses test-owned clip storage, real graph identity
        // from the current guarded request, and a nonzero local scope token.
        // This is not an actual activation or OAR selection hook.
        std::uintptr_t behavior=0;
        ReadValue(probeCharacter+0x58,behavior);
        ale::ClipSidecar association;
        ale::ClipSidecar::Identity identity{
            reinterpret_cast<std::uintptr_t>(&CurrentProbeStorage()),
            probeCharacter,behavior,current.set,independentGeneration};
        const auto source=CurrentProbeStorage().index;
        const bool attached=association.attach(identity,{id,source});
        const auto selected=association.resolve(identity,source);
        const bool associated=attached&&selected&&selected->extended==id&&
            independentRegistry.acquire(independentGeneration,selected->extended)==handle;
        Log("HKX binding stage 56: "+std::string(associated?"PASS":"INCONCLUSIVE")+
            " scoped test clip identity -> extended registry; no live clip redirection");
        auto wrong=identity;++wrong.scope;
        const bool fallback=associated&&!association.resolve(wrong,source)&&
            !association.resolve(identity,static_cast<std::uint16_t>(source+1));
        // Read-only native consumer discovery. The activation body loads
        // wrapper+0x10 and then calls one of two animation-control paths.
        // Decode only known instruction boundaries, never invoke candidates.
        static bool consumerCaptured=false;
        if(!consumerCaptured) {
            consumerCaptured=true;
            const REL::Relocation<std::uintptr_t> activate{REL::ID(59252)};
            const auto exe=::GetModuleHandleW(nullptr);
            auto follow=[&](std::size_t off,const std::array<unsigned char,5>& expected,const char* label){
                std::array<unsigned char,5> bytes{};
                const auto site=activate.address()+off;
                if(!ReadValue(site,bytes)||bytes!=expected)return false;
                std::int32_t displacement=0;std::memcpy(&displacement,bytes.data()+1,4);
                const auto target=static_cast<std::uintptr_t>(static_cast<std::intptr_t>(site+5)+displacement);
                if(!ExecutableInModule(target,exe))return false;
                SnapshotLoaderEntry(target,label);return true;
            };
            std::array<unsigned char,9> consumer{};
            const bool consumerOK=ReadValue(activate.address()+0x180,consumer)&&
                consumer==std::array<unsigned char,9>{0x74,0x09,0x49,0x8b,0x7d,0x10,0xeb,0x05,0x45};
            Log("HKX binding stage 62: "+std::string(consumerOK?"PASS":"INCONCLUSIVE")+
                " native activation consumes wrapper binding pointer");
            const bool rebind=follow(0x19c,{0xe8,0xff,0x31,0x11,0x00},"animation control existing binding candidate");
            const bool construct=follow(0x1e0,{0xe8,0xcb,0xb8,0x10,0x00},"animation control constructor candidate");
            Log("HKX binding stage 63: "+std::string(rebind&&construct?"PASS":"INCONCLUSIVE")+
                " control call targets captured; invocation ABI not established");
            std::uintptr_t wrapperVT=0;
            std::memcpy(&wrapperVT,wrapperHeader.data(),8);
            unsigned found=0;
            for(unsigned slot=0;slot<3;++slot) {
                std::uintptr_t fn=0;
                if(ReadValue(wrapperVT+slot*8,fn)&&ExecutableInModule(fn,exe)){
                    SnapshotLoaderEntry(fn,"native wrapper virtual candidate "+std::to_string(slot));++found;
                }
            }
            const REL::Relocation<std::uintptr_t> addRef{REL::ID(57010)},removeRef{REL::ID(57011)};
            const bool refs=ExecutableInModule(addRef.address(),exe)&&ExecutableInModule(removeRef.address(),exe);
            if(refs){SnapshotLoaderEntry(addRef.address(),"Havok AddReference candidate");
                SnapshotLoaderEntry(removeRef.address(),"Havok RemoveReference candidate");}
            Log("HKX binding stage 64: "+std::string(found&&refs?"PASS":"INCONCLUSIVE")+
                " ownership code captured; no refcount calls");
            // Follow exact call/tail-jump boundaries in the derived control
            // constructor and non-deleting destructor. No speculative calls.
            const auto base=reinterpret_cast<std::uintptr_t>(exe);
            const auto ctor=base+0xbd9200;
            const auto dtor=base+0xbd93b0;
            auto traceRelative=[&](std::uintptr_t site,const std::array<unsigned char,5>& expected,
                std::uintptr_t expectedTarget,const char* label) {
                std::array<unsigned char,5> actual{};
                if(!ReadValue(site,actual)||actual!=expected)return false;
                std::int32_t disp=0;std::memcpy(&disp,actual.data()+1,4);
                const auto target=static_cast<std::uintptr_t>(static_cast<std::intptr_t>(site+5)+disp);
                if(target!=expectedTarget||!ExecutableInModule(target,exe))return false;
                SnapshotLoaderEntry(target,label);return true;
            };
            Log("HKX control stage 67: "+std::string(rebind?"PASS":"INCONCLUSIVE")+
                " corrected existing binding consumer call at Activate+0x19c");
            const bool baseCtor=construct&&traceRelative(ctor+0x1d,
                {0xe8,0x7e,0x75,0x00,0x00},base+0xbe07a0,"base animation control constructor");
            Log("HKX control stage 68: "+std::string(baseCtor?"PASS":"INCONCLUSIVE")+
                " base constructor captured, not invoked");
            // Derived constructor writes a binding pointer and explicit
            // state fields. Confirm the exact machine-code anchors.
            std::array<unsigned char,12> bindingStore{};
            std::array<unsigned char,11> argStore{};
            const bool layout=construct&&ReadValue(ctor+0x53,bindingStore)&&
                bindingStore==std::array<unsigned char,12>{0x48,0x89,0x5e,0x38,0xc7,0x46,0x58,0,0,0x80,0x3f,0x48}&&
                ReadValue(ctor+0x69,argStore)&&
                argStore==std::array<unsigned char,11>{0x89,0x7e,0x68,0x48,0x89,0x86,0xb8,0,0,0,0x0f};
            Log("HKX control stage 69: "+std::string(layout?"PASS":"INCONCLUSIVE")+
                " derived control binding+0x38, state parameter+0x68; 0xc0 bytes at caller");
            // Verify zero-flag early-return branches INCLUDING destinations
            // in both functions, then call on private, zero-flag storage only.
            // No actual Havok object, no engine refcount modification.
            std::array<unsigned char,20> addHead{},removeHead{};
            std::array<unsigned char,6> addTail{};
            std::array<unsigned char,6> removeTail{};
            const bool bypass=refs&&addRef.address()==base+0xa882e0&&
                removeRef.address()==base+0xa883a0&&
                ReadValue(addRef.address(),addHead)&&ReadValue(removeRef.address(),removeHead)&&
                addHead==std::array<unsigned char,20>{0x40,0x57,0x48,0x83,0xec,0x20,0x66,0x83,0x79,0x08,0x00,0x48,0x8b,0xf9,0x0f,0x84,0x98,0,0,0}&&
                removeHead==std::array<unsigned char,20>{0x40,0x53,0x48,0x83,0xec,0x20,0x66,0x83,0x79,0x08,0x00,0x48,0x8b,0xd9,0x0f,0x84,0xdc,0,0,0}&&
                ReadValue(addRef.address()+0xac,addTail)&&
                addTail==std::array<unsigned char,6>{0x48,0x83,0xc4,0x20,0x5f,0xc3}&&
                ReadValue(removeRef.address()+0xf0,removeTail)&&
                removeTail==std::array<unsigned char,6>{0x48,0x83,0xc4,0x20,0x5b,0xc3};
            bool bypassOK=false;
            if(bypass) {
                alignas(16) std::array<unsigned char,0x48> privateHeader{};
                // Deliberate nonzero reference count, zero allocation flags.
                privateHeader[0x0a]=7;
                const auto before=privateHeader;
                using RefFn=void(*)(void*);
                reinterpret_cast<RefFn>(addRef.address())(privateHeader.data());
                reinterpret_cast<RefFn>(removeRef.address())(privateHeader.data());
                bypassOK=privateHeader==before;
            }
            Log("HKX control stage 70: "+std::string(bypassOK?"PASS":"INCONCLUSIVE")+
                " zero-flag refcount bypass on private storage only; no native ownership proof");
            const bool baseDtor=traceRelative(dtor+0x7a,
                {0xe9,0x21,0x75,0x00,0x00},base+0xbe0950,"base animation control destructor");
            SnapshotLoaderEntry(dtor,"derived animation control non-deleting destructor candidate");
            // Trace derived update function for next isolated playback step.
            SnapshotLoaderEntry(ctor+0x240,"animation control time update candidate");
            Log("HKX control stage 71: "+std::string(baseDtor?"PASS":"INCONCLUSIVE")+
                " destructor targets captured; no destructor invocation");
            Log("HKX control stage 72: superseded by stage 76 isolated constructor");
            Log("HKX control stage 73: superseded by stage 78 isolated attachment");
            Log("HKX control stage 74: superseded by stage 82 isolated cleanup");

        }
        Log("HKX binding stage 65: SKIP engine consumption requires finished animation/binding, verified control ABI and lifetime; private chain="+
            std::to_string(chain)+" skeleton="+std::to_string(skeletonOK)+" lookup="+std::to_string(lookup));
        association.retire();
        Log("HKX binding stage 57: "+std::string(fallback&&lookup&&!association.resolve(identity,source)?"PASS":"INCONCLUSIVE")+
            " wrong identity/index and retired scope rejected; private reader fallback verified");






    }

    void ReleaseLiveProbe(const ale::BindingObservation& before) {
        if (!probeOwnReference || probeReleased ||
            before.set!=probeSet || before.wrapper!=probeWrapper ||
            before.state!=ale::Residency::resident ||
            (CurrentProbeStorage().userData!=4 && CurrentProbeStorage().userData!=12)) {
            Log("Live probe: release guard rejected; retained");
            livePhase=LivePhase::failed; return;
        }
        const REL::Relocation<std::uintptr_t> singleton{REL::ID(407512)};
        const REL::Relocation<std::uintptr_t> expectedTable{RE::VTABLE_AnimationFileManagerSingleton[0]};
        std::uintptr_t address=0,table=0,entry=0;
        if (!ReadValue(singleton.address(),address) || address!=probeLoaderAddress ||
            !ReadValue(address,table) || table!=expectedTable.address() ||
            !ReadValue(table+24,entry) ||
            !ExecutableInModule(entry,::GetModuleHandleW(L"AnimationInjector.dll"))) {
            Log("Live probe: release loader identity changed; retained"); livePhase=LivePhase::failed; return;
        }
        // The graph lock is held by the caller. Observe only; never retain pointers.
        try { ProbeExtendedShadow(probeCharacter,CurrentProbeStorage().index,before); }
        catch (...) { Log("Sidecar shadow: allocation/observation failed"); }
        if (!liveReload) {
            try { ProbeIndependentHKX(probeName,before); ReportBundleHeader(before); ProbeBindingOwnership(before); }
            catch (...) { Log("Sidecar ownership: INCONCLUSIVE exception; scoped references released"); }
        }
        auto* loader=reinterpret_cast<RE::AnimationFileManagerSingleton*>(address);
        try { ProbeMultiLeaseRegistry(loader,table,reinterpret_cast<FileFn>(entry),before); }
        catch (...) { Log("Sidecar registry: INCONCLUSIVE exception; persistent request storage not recycled"); }
        const bool secondLease=AcquireSecondLease(loader,table,before);
        probeReleased=true;
        const auto& ctx=*reinterpret_cast<const RE::hkbContext*>(&CurrentProbeContext());
        const auto priorState=CurrentProbeStorage().userData;
        const auto result=reinterpret_cast<FileFn>(entry)(
            reinterpret_cast<RE::AnimationFileManagerSingleton*>(address),ctx,
            reinterpret_cast<RE::hkbClipGenerator*>(&CurrentProbeStorage()),nullptr);
        ale::BindingObservation after{};
        const auto desc=LoaderBindingSnapshot(probeCharacter,CurrentProbeStorage().index,&after);
        livePhase=(CurrentProbeStorage().userData==0 && after.set==probeSet && after.wrapper==probeWrapper && (after.state==ale::Residency::absent || after.state==ale::Residency::resident))?LivePhase::completed:LivePhase::failed;
        Log("Live probe: Unload result="+std::to_string(result)+" userData="+
            std::to_string(priorState)+"->"+std::to_string(CurrentProbeStorage().userData)+
            " binding={"+desc+"}; shared slot never reusable by ALE");
        if (secondLease && !ReleaseSecondLease(loader,reinterpret_cast<FileFn>(entry),before,after))
            livePhase=LivePhase::failed;
        else if (!liveReload && leaseStorageBank[activeLiveProbe].userData!=0)
            livePhase=LivePhase::failed;
        if(!liveReload && livePhase==LivePhase::completed) {
            try {ProbeAfterNativeRelease();}
            catch (...) {Log("HKX independent stage 44: INCONCLUSIVE exception");}
        }
    }
    // Bounded preflight of actual file bytes before any native Queue.
    // This filters unsupported candidates, not a guarantee of sampling.
    bool PreflightIndependentCandidate(std::string name,bool* motion=nullptr) {
        if(motion)*motion=false;
        std::replace(name.begin(),name.end(),'/',static_cast<char>(92));
        auto lower=name;
        std::transform(lower.begin(),lower.end(),lower.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
        if(lower.starts_with("data\\meshes\\"))name.erase(0,5);
        else if(!lower.starts_with("meshes\\"))name="meshes\\actors\\character\\"+name;
        const fs::path path(name);
        if(path.is_absolute()||path.has_root_name()||
            std::any_of(path.begin(),path.end(),[](const auto& p){return p=="..";}))return false;
        std::array<unsigned char,64> header{};
        RE::BSResourceNiBinaryStream stream(name.c_str());
        if(!stream.good()||!stream.read(header.data(),64))return false;
        const auto n=ale::PackU32(header.data()+20);
        if(!n||n>32)return false;
        std::vector<unsigned char> bytes(64+48ULL*n);
        std::copy(header.begin(),header.end(),bytes.begin());
        if(!stream.read(bytes.data()+64,static_cast<std::uint32_t>(bytes.size()-64)))return false;
        const auto layout=ale::InspectPack(bytes,false);
        if(!layout.tables||layout.extent>4*1024*1024)return false;
        const auto prefix=bytes.size();bytes.resize(layout.extent);
        if(bytes.size()>prefix&&!stream.read(bytes.data()+prefix,static_cast<std::uint32_t>(bytes.size()-prefix)))return false;
        const auto parsed=ale::InspectPack(bytes,true);
        if(!parsed.fixups)return false;
        const auto pack=ale::RelocatePack(bytes,parsed);
        if(motion&&pack.linked)*motion=pack.edges.contains(pack.animation+0x20);
        return pack.linked&&(pack.type==3||pack.type==5)&&pack.tracks>0&&
            pack.tracks<=4096&&pack.floatTracks<=4096;
    }
    // Separate from the synthetic independent control suite: its registry
    // retires after testing. This registry owns only non-executable pack data.
    struct CatalogPayload {
        std::shared_ptr<const ProducerCatalog> catalog;
        std::uint32_t id=0;
        ale::PackRelocated pack;
        std::optional<ale::BindingLayout> bindingLayout;
        std::optional<ale::PreparedSplinePlayback> offlinePlayback;
    };
    std::mutex catalogPayloadMutex;
    std::shared_ptr<const CatalogPayload> catalogPayload;
    // Resolve only through the retained wide path, never construct a
    // filesystem path from an untrusted rejection string. Same generation
    // and inventory identity are required at both ends of the operation.
    std::shared_ptr<const CatalogPayload> ResolveCatalogPayload(
        const std::shared_ptr<const ProducerCatalog>& catalog,std::uint32_t id){
        if(!catalog)return {};
        const auto n=ale::AdditionalIds::ordinal(id,catalog->capacity);
        if(!n||*n>=catalog->loosePaths.size())return {};
        const auto pos=catalog->nativeCount+*n;
        if(pos>=catalog->names.size())return {};
        const auto found=catalog->ids.find(catalog->names[pos]);
        if(found==catalog->ids.end()||found->second!=id)return {};
        std::ifstream file(catalog->loosePaths[*n],std::ios::binary|std::ios::ate);
        if(!file)return {};
        const auto size=file.tellg();
        if(size<64||size>4*1024*1024)return {};
        std::vector<unsigned char> bytes(static_cast<std::size_t>(size));
        file.seekg(0);
        if(!file.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size())))return {};
        const auto parsed=ale::InspectPack(bytes,true);
        if(!parsed.fixups)return {};
        auto pack=ale::RelocatePack(bytes,parsed);
        if(!pack.linked||(pack.type!=3&&pack.type!=5)||!pack.tracks||pack.tracks>4096||pack.floatTracks>4096)return {};
        auto payload=std::make_shared<CatalogPayload>();
        payload->catalog=catalog;
        payload->id=id;
        payload->pack=std::move(pack);
        for(const auto& [from,to]:payload->pack.edges){
            std::uintptr_t ptr=0;
            if(from>payload->pack.bytes.size()||payload->pack.bytes.size()-from<sizeof(ptr)||
                to>=payload->pack.bytes.size())return {};
            std::memcpy(&ptr,payload->pack.bytes.data()+from,sizeof(ptr));
            if(ptr!=reinterpret_cast<std::uintptr_t>(payload->pack.bytes.data()+to))return {};
        }
        ale::BindingLayoutIssue layoutIssue{};
        payload->bindingLayout=ale::CheckBindingLayout(payload->pack,parsed,ale::BindingLayoutPolicy::ExplicitOnly,&layoutIssue);
        if(!payload->bindingLayout)Log("Catalog binding rejected: issue="+std::to_string(static_cast<unsigned>(layoutIssue))+
            " transformMap="+std::to_string(payload->pack.transformMap)+" tracks="+std::to_string(payload->pack.tracks));
        // Decode only this resolved loose asset, never the entire catalog.
        // Keep the existing native-layout policy independent of this path.
        if(payload->pack.type==5){
            try{payload->offlinePlayback=ale::PrepareSplinePlayback(bytes,parsed,payload->pack);}
            catch(const std::exception& ex){Log(std::string("Catalog offline decode exception: ")+ex.what());}
        }
        return payload;
    }
    // Read only the two fixed character skeleton resource files using the
    // same bounded resource stream API already used by HKX inspection.
    ale::SkeletonResourceResult ReadCatalogSkeletonResource(const char* path){
        return ale::ReadSkeletonResource([&](std::vector<unsigned char>& bytes){
            RE::BSResourceNiBinaryStream stream(path);
            return stream.good()&&stream.read(bytes.data(),static_cast<std::uint32_t>(bytes.size()));
        });
    }
    // Snapshot the player graph's animation skeleton while the graph manager
    // owns it and its update lock is held. Return only owned portable values.
    std::optional<ale::SkeletonData> CopyGraphSkeleton(const RE::hkaSkeleton& s,std::string& reason){
        const auto validArray=[](const auto& a){
            return a.size()>=0&&a.size()<=4096&&a.capacity()>=a.size()&&
                (!a.size()||a.data()!=nullptr);
        };
        reason="bones="+std::to_string(s.bones.size())+
            " parents="+std::to_string(s.parentIndices.size())+
            " referencePose="+std::to_string(s.referencePose.size())+
            " referenceFloats="+std::to_string(s.referenceFloats.size())+
            " floatSlots="+std::to_string(s.floatSlots.size());
        if(!validArray(s.bones)||!validArray(s.parentIndices)||
           !validArray(s.referencePose)||!validArray(s.referenceFloats)||
           !validArray(s.floatSlots)||!s.bones.size()||
           s.bones.size()!=s.parentIndices.size()||s.bones.size()!=s.referencePose.size()||
           s.referenceFloats.size()!=s.floatSlots.size()){reason+=" invalid-array-shape";return {};}
        ale::SkeletonData out;
        auto copyName=[](const RE::hkStringPtr& name,std::string& value){
            return ReadSmallString(reinterpret_cast<std::uintptr_t>(name.c_str()),value)&&!value.empty();
        };
        if(!copyName(s.name,out.name)){reason+=" invalid-skeleton-name";return {};}
        for(std::int32_t i=0;i<s.bones.size();++i){
            const auto& bone=s.bones[i];
            std::string name;
            if(!copyName(bone.name,name)){reason+=" invalid-bone-name index="+std::to_string(i);return {};}
            const auto& native=s.referencePose[i];
            float t[4],q[4],scale[4];
            _mm_storeu_ps(t,native.translation.quad);
            _mm_storeu_ps(q,native.rotation.vec.quad);
            _mm_storeu_ps(scale,native.scale.quad);
            ale::DecodedTransform pose;
            pose.translation={t[0],t[1],t[2]};pose.rotation={q[0],q[1],q[2],q[3]};
            pose.scale={scale[0],scale[1],scale[2]};
            auto normalized=ale::NormalizeQuaternion(pose.rotation);
            if(!normalized){reason+=" invalid-rotation index="+std::to_string(i);return {};}
            pose.rotation=*normalized;
            out.boneNames.push_back(std::move(name));
            out.parents.push_back(s.parentIndices[i]);
            out.lockTranslation.push_back(bone.lockTranslation);
            out.reference.push_back(pose);
        }
        for(std::int32_t i=0;i<s.floatSlots.size();++i){
            std::string name;
            if(!copyName(s.floatSlots[i],name)){reason+=" invalid-float-name index="+std::to_string(i);return {};}
            out.floatNames.push_back(std::move(name));
            out.referenceFloats.push_back(s.referenceFloats[i]);
        }
        if(!ale::ValidateSkeletonSnapshot(out)){reason+=" invalid-snapshot-values";return {};}
        return out;
    }
    // Select scaled first, then unscaled; the latter is diagnostic only,
    // since it need not represent the current actor's scaled reference pose.
    struct GraphSkeletonSnapshot {
        std::optional<ale::SkeletonData> data,unscaled;
        ale::GraphPoseReport graphPose;
        std::string reason,source,unscaledReason,rigName,ragdollName;
        std::vector<std::string> mapperFiles;
        std::vector<std::int32_t> lodBones;
        int mapperCount=-1;
        bool ragdollToAnimation=false,animationToRagdoll=false,mirrored=false;
    };
    GraphSkeletonSnapshot SnapshotCatalogGraphSkeleton(){
        GraphSkeletonSnapshot out;
        auto* player=RE::PlayerCharacter::GetSingleton();
        RE::BSTSmartPointer<RE::BSAnimationGraphManager> manager;
        if(!player){out.reason="player-unavailable";return out;}
        if(!player->GetAnimationGraphManager(manager)||!manager){
            out.reason="manager-unavailable";return out;
        }
        RE::BSSpinLockGuard guard(manager->GetRuntimeData().updateLock);
        out.reason="DefaultFemale-not-found";
        for(const auto& graph:manager->graphs){
            if(!graph||_stricmp(graph->projectName.c_str(),"DefaultFemale")!=0)continue;
            const auto* setup=graph->characterInstance.setup.get();
            if(!setup){out.reason="setup-unavailable";continue;}
            out.reason.clear();
            // Owned strings/counts only; do not inspect opaque mapper objects.
            out.rigName.clear();out.ragdollName.clear();out.mapperFiles.clear();out.lodBones.clear();
            const auto& mappers=setup->retargetingSkeletonMappers;
            out.mapperCount=mappers.size()>=0&&mappers.size()<=64&&mappers.capacity()>=mappers.size()?
                mappers.size():-1;
            out.ragdollToAnimation=setup->ragdollToAnimationSkeletonMapper.get()!=nullptr;
            out.animationToRagdoll=setup->animationToRagdollSkeletonMapper.get()!=nullptr;
            out.mirrored=setup->mirroredSkeleton.get()!=nullptr;
            const auto* data=setup->data.get();
            if(data){
                const auto& lod=data->numBonesPerLod;
                if(lod.size()>=0&&lod.size()<=64&&lod.capacity()>=lod.size()&&(!lod.size()||lod.data()))
                    for(std::int32_t i=0;i<lod.size();++i)out.lodBones.push_back(lod[i]);
                const auto* strings=data->stringData.get();
                if(strings){
                    auto copy=[](const RE::hkStringPtr& native,std::string& text){
                        std::string value;
                        if(ReadSmallString(reinterpret_cast<std::uintptr_t>(native.c_str()),value)&&
                           std::all_of(value.begin(),value.end(),[](unsigned char c){return c>=32&&c<127;}))
                            text=std::move(value);
                    };
                    copy(strings->rigName,out.rigName);copy(strings->ragdollName,out.ragdollName);
                    const auto& files=strings->retargetingSkeletonMapperFilenames;
                    if(files.size()>=0&&files.size()<=64&&files.capacity()>=files.size()&&(!files.size()||files.data()))
                        for(std::int32_t i=0;i<files.size();++i){
                            std::string name;copy(files[i],name);out.mapperFiles.push_back(std::move(name));
                        }
                }
            }
            const auto* scaled=setup->animationSkeleton.get();
            const auto* unscaled=setup->unscaledAnimationSkeleton.get();
            out.data=scaled?CopyGraphSkeleton(*scaled,out.reason):std::nullopt;
            if(!scaled)out.reason="animation:null";
            out.unscaled=unscaled?CopyGraphSkeleton(*unscaled,out.unscaledReason):std::nullopt;
            if(!unscaled)out.unscaledReason="null";
            if(out.data){
                try{out.graphPose=ObserveGraphLocalPose(graph->characterInstance,*out.data,"catalog-graph");}
                catch(...){/* read-only diagnostic must not affect skeleton discovery */}
                out.source="animation";return out;
            }
            if(out.unscaled){out.data=std::move(out.unscaled);out.source="unscaled";return out;}
            out.reason+="; unscaled:"+out.unscaledReason;
        }
        return out;
    }
    // Main-thread-only payload and budget; input sink reads only the atomic
    // pending flag. Retains at most one already decoded catalog asset.
    ale::SkeletonRetryController<CatalogPayload,ProbeClock> skeletonRetry;
    std::atomic<bool> skeletonRetryPending{false};
    void ClearSkeletonRetry(){
        skeletonRetryPending.store(false,std::memory_order_release);
        skeletonRetry.clear();
    }
    void SuspendSkeletonRetry(){
        skeletonRetryPending.store(false,std::memory_order_release);
        skeletonRetry.preLoad();
        if(skeletonRetry.payload())
            Log("HKX live stage 174: PAUSED on PreLoadGame; private asset retained");
    }
    void ResumeSkeletonRetry(){
        if(!skeletonRetry.payload()||skeletonRetry.active())return;
        bool current=false;
        {std::scoped_lock lock(producerMutex);current=producerCatalog==skeletonRetry.payload()->catalog;}
        if(!current||!skeletonRetry.payload()->offlinePlayback){
            Log("HKX live stage 174: STOP catalog changed or decoded asset unavailable before resume");
            ClearSkeletonRetry();return;
        }
        if(!skeletonRetry.resume(ProbeClock::now()))return;
        skeletonRetryPending.store(true,std::memory_order_release);
        Log("HKX live stage 174: ARMED catalog ID="+std::to_string(skeletonRetry.payload()->id)+
            " epoch="+std::to_string(skeletonRetry.epoch()));
    }
    // Diagnostic only: matching names and hierarchy between skeletons do not
    // establish the source skeleton of an unnamed HKX animation.
    void ReportSkeletonOrder(const ale::SkeletonData& skeleton,const std::string& source){
        Log("HKX live stage 175: OBSERVED source="+source+" skeleton="+skeleton.name+
            " bones="+std::to_string(skeleton.boneNames.size())+
            " floats="+std::to_string(skeleton.floatNames.size()));
        for(std::size_t i=0;i<skeleton.boneNames.size()&&i<256;++i)
            Log("  skeleton bone source="+source+" index="+std::to_string(i)+
                " parent="+std::to_string(skeleton.parents[i])+" name="+skeleton.boneNames[i]);
        for(std::size_t i=0;i<skeleton.floatNames.size()&&i<64;++i)
            Log("  skeleton float source="+source+" index="+std::to_string(i)+" name="+skeleton.floatNames[i]);
    }
    void ReportHierarchyCandidate(const ale::SkeletonData& source,const ale::SkeletonData& target,
        std::size_t tracks,const std::string& label){
        auto map=ale::CompareSkeletonHierarchy(source,target);
        Log("HKX live stage 175: "+std::string(map?"OBSERVED":"INCONCLUSIVE")+
            " candidate="+label+" sourceBones="+std::to_string(source.boneNames.size())+
            " targetBones="+std::to_string(target.boneNames.size())+
            " tracks="+std::to_string(tracks)+" trackCountMatchesSource="+
            std::to_string(source.boneNames.size()==tracks)+
            " mapped="+std::to_string(map?map->size():0)+"; source animation order NOT verified");
    }
    // Only called after the graph snapshot lock has been released.
    // A small diagnostic sample, never a fallback to unverified mapping.
    void ProbeCatalogPlaybackFrames(const std::shared_ptr<const CatalogPayload>& primary,
        const ale::SkeletonData& target){
        if(!primary||!primary->catalog)return;
        const auto catalog=primary->catalog;
        const auto start=ProbeClock::now();
        unsigned examined=0,decoded=0,mappingRejected=0,frameRejected=0;
        bool passed=false;
        for(auto id:ale::CatalogFrameCandidates(catalog->capacity,primary->id)){
            if(examined&&ProbeClock::now()-start>=std::chrono::milliseconds(250))break;
            {std::scoped_lock lock(producerMutex);if(producerCatalog!=catalog)break;}
            ++examined;
            try{
                auto payload=id==primary->id?primary:ResolveCatalogPayload(catalog,id);
                if(!payload||!payload->offlinePlayback)continue;
                ++decoded;
                auto asset=std::shared_ptr<const ale::PreparedSplinePlayback>(payload,&*payload->offlinePlayback);
                const auto result=ale::ProbeCatalogFrames(std::move(asset),catalog->capacity,id,target);
                if(result.status==ale::CatalogFrameStatus::MappingRejected){++mappingRejected;continue;}
                if(result.status!=ale::CatalogFrameStatus::Passed){++frameRejected;continue;}
                {std::scoped_lock lock(producerMutex);if(producerCatalog!=catalog)break;}
                Log("HKX live stage 178: PASS catalog ID="+std::to_string(id)+
                    " sparse bones="+std::to_string(result.bones)+
                    " floats="+std::to_string(result.floats)+
                    " samples="+std::to_string(result.samples)+
                    " projectedEvents="+std::to_string(result.events)+
                    " rawMotion="+std::to_string(result.motion)+
                    "; private frame dry run; no graph writes or native playback");
                passed=true;break;
            }catch(const std::exception&){++frameRejected;}
        }
        Log("HKX live stage 179: "+std::string(passed?"PASS":"INCONCLUSIVE")+
            " bounded candidate search examined="+std::to_string(examined)+
            " decoded="+std::to_string(decoded)+
            " mappingRejected="+std::to_string(mappingRejected)+
            " frameRejected="+std::to_string(frameRejected)+
            "; diagnostic sample only, no inventory or playback cap");
    }
    bool SampleCatalogSkeleton(const std::shared_ptr<const CatalogPayload>& payload,bool fallback){
        if(!payload||!payload->offlinePlayback)return false;
        const auto& asset=*payload->offlinePlayback;
        const auto id=payload->id;
        auto snapshot=SnapshotCatalogGraphSkeleton();
        auto& graphSkeleton=snapshot.data;
        const auto namedTracks=std::count_if(asset.annotations.tracks.begin(),asset.annotations.tracks.end(),
            [](const auto& t){return !t.name.empty();});
        if(graphSkeleton){
            Log("HKX live stage 174: PASS graph skeleton snapshot project=DefaultFemale skeleton="+
                graphSkeleton->name+" bones="+std::to_string(graphSkeleton->reference.size())+
                " floatSlots="+std::to_string(graphSkeleton->referenceFloats.size())+
                " animationTracks="+std::to_string(asset.binding.transforms)+
                " namedTracks="+std::to_string(namedTracks)+
                " source="+snapshot.source+"; copied values only");
            const auto evidence=ale::CheckSkeletonEvidence(asset,*graphSkeleton);
            auto step=snapshot.source=="animation"?ale::AdvanceNamedSkeletonPlayback(asset,*graphSkeleton,0,asset.clip.duration*.5,false):std::nullopt;
            Log("HKX live stage 173: "+std::string(step?"PASS":"INCONCLUSIVE")+
                " catalog ID="+std::to_string(id)+" source=loaded-graph"+
                " evidence="+ale::SkeletonEvidenceName(evidence)+" skeletonSource="+snapshot.source+
                "; private pose only, no native publication");
            if(snapshot.source=="animation"){
                try{
                    const auto prefix=ale::InspectPrefixCandidate(asset,*graphSkeleton,*graphSkeleton);
                    const bool allowHypothesis=prefix.status==ale::PrefixCandidateStatus::UnnamedHypothesis||
                        prefix.status==ale::PrefixCandidateStatus::PartiallyNamedHypothesis||
                        prefix.status==ale::PrefixCandidateStatus::FullyNamedCandidate;
                    // The experiment does not authorize either explicit or omitted
                    // mapping for normal sessions. Named conflicts block a prefix trial.
                    ReportSnapshotAdapter(asset.clip,asset.binding,*graphSkeleton,
                        snapshot.graphPose,allowHypothesis,"catalog-ID-"+std::to_string(id));
                }catch(...){Log("HKX live stage 190: INCONCLUSIVE catalog adapter exception");}
                try{ProbeCatalogPlaybackFrames(payload,*graphSkeleton);}
                catch(const std::exception&){Log("HKX live stage 179: INCONCLUSIVE private frame diagnostic exception");}
                Log("HKX live stage 180: OBSERVED graph rig="+snapshot.rigName+
                    " ragdoll="+snapshot.ragdollName+
                    " retargetMapperCount="+std::to_string(snapshot.mapperCount)+
                    " mapperFiles="+std::to_string(snapshot.mapperFiles.size())+
                    " ragdollToAnimation="+std::to_string(snapshot.ragdollToAnimation)+
                    " animationToRagdoll="+std::to_string(snapshot.animationToRagdoll)+
                    " mirrored="+std::to_string(snapshot.mirrored)+
                    "; setup metadata, not export-rig proof");
                for(std::size_t i=0;i<snapshot.mapperFiles.size();++i)
                    Log("  rig mapper file index="+std::to_string(i)+" name="+snapshot.mapperFiles[i]);
                for(std::size_t i=0;i<snapshot.lodBones.size();++i)
                    Log("  rig LOD index="+std::to_string(i)+" bones="+std::to_string(snapshot.lodBones[i]));
                ReportSkeletonOrder(*graphSkeleton,"animation");
                if(snapshot.unscaled){
                    ReportSkeletonOrder(*snapshot.unscaled,"unscaled");
                    ReportHierarchyCandidate(*snapshot.unscaled,*graphSkeleton,asset.binding.transforms,"unscaled-to-animation");
                }else Log("HKX live stage 175: INCONCLUSIVE unscaled snapshot "+snapshot.unscaledReason);
                if(step)return true;
                // On mapping failure, inspect fixed resource skeletons too;
                // their hierarchy alone cannot authorize unnamed tracks.
                fallback=true;
            }
        }else Log("HKX live stage 174: INCONCLUSIVE "+snapshot.reason+
            " attempt="+std::to_string(skeletonRetry.attempts()));
        if(!fallback)return false;

        const auto paths=ale::RigResourceCandidates(snapshot.rigName);
        for(const auto& path:paths){
            try{
                auto resource=ReadCatalogSkeletonResource(path.c_str());
                const auto& collection=resource.collection;
                Log("HKX live stage 181: "+std::string(collection.complete()?"OBSERVED":"INCONCLUSIVE")+
                    " path="+path+" extent="+std::to_string(resource.extent)+
                    " skeletonObjects="+std::to_string(resource.objects)+" reason="+resource.reason+
                    "; resource discovery only");
                for(const auto& entry:collection.entries){
                    const auto label=path+" objectOffset="+std::to_string(entry.offset);
                    if(!entry.skeleton){
                        Log("HKX live stage 182: INCONCLUSIVE "+label+" reason="+entry.reason);
                        continue;
                    }
                    const auto& skeleton=*entry.skeleton;
                    Log("HKX live stage 182: OBSERVED "+label+
                        " skeleton="+skeleton.name+" bones="+std::to_string(skeleton.boneNames.size())+
                        " floats="+std::to_string(skeleton.floatNames.size())+
                        "; object parsed, rig role not selected");
                    ReportSkeletonOrder(skeleton,label);
                    if(graphSkeleton&&snapshot.source=="animation"){
                        ReportHierarchyCandidate(skeleton,*graphSkeleton,asset.binding.transforms,label);
                        const auto common=ale::InspectCommonRigPrefix(skeleton,*graphSkeleton);
                        if(common.valid){
                            const auto prefix=ale::InspectPrefixCandidate(asset,skeleton,*graphSkeleton);
                            const auto dry=ale::ProbePartialTrackHypothesis(asset,skeleton,*graphSkeleton);
                            Log("HKX live stage 187: OBSERVED "+label+
                                " commonBones="+std::to_string(common.bones)+
                                " commonFloats="+std::to_string(common.floatSlots)+
                                " commonLockDifferences="+std::to_string(common.lockMismatches)+
                                " commonReferenceCompared="+std::to_string(common.referenceCompared)+
                                " commonTranslationError="+std::to_string(common.referenceErrors.translation.value)+
                                " commonRotationErrorDegrees="+std::to_string(common.referenceErrors.rotationDegrees.value)+
                                " commonScaleError="+std::to_string(common.referenceErrors.scale.value)+
                                " prefixStatus="+std::to_string(static_cast<unsigned>(prefix.status))+
                                " namedTracks="+std::to_string(prefix.namedTracks)+
                                " hypothesisFrameStatus="+std::to_string(static_cast<unsigned>(dry.status))+
                                " samples="+std::to_string(dry.samples)+
                                " animatedBones="+std::to_string(dry.animatedBones)+
                                " untouchedBones="+std::to_string(dry.untouchedBones)+
                                " untouchedFloats="+std::to_string(dry.untouchedFloats)+
                                "; isolated hypothesis only, mappingAuthorized=0 nativePlaybackVerified=0");
                        }
                    }
                }
                // Compare each resource object to the owned live snapshot
                // after the graph manager lock has been released.
                if(graphSkeleton&&snapshot.source=="animation"){
                    auto owned=std::shared_ptr<const ale::PreparedSplinePlayback>(payload,&asset);
                    const auto report=ale::InspectResourceMapping(collection,*graphSkeleton,
                        std::move(owned),payload->catalog->capacity,id);
                    for(const auto& row:report.objects){
                        const auto& errors=row.identity.referenceErrors;
                        Log("HKX live stage 183: OBSERVED path="+path+
                            " objectOffset="+std::to_string(row.offset)+
                            " identity="+ale::RigIdentityName(row.identity.status)+
                            " mappedBones="+std::to_string(row.identity.mappedBones)+
                            " referenceCompared="+std::to_string(errors.frames)+
                            " translationError="+std::to_string(errors.translation.value)+
                            " rotationErrorDegrees="+std::to_string(errors.rotationDegrees.value)+
                            " scaleError="+std::to_string(errors.scale.value)+
                            " floatError="+std::to_string(errors.floats.value)+
                            " sourceTrackCountMatches="+std::to_string(row.sourceTrackCountMatches)+
                            " namedEvidence="+ale::SkeletonEvidenceName(row.namedEvidence)+
                            "; no export-rig assertion");
                    }
                    Log("HKX live stage 184: OBSERVED path="+path+
                        " selection="+ale::RigSelectionName(report.selection)+
                        " offset="+(report.selectedOffset?std::to_string(*report.selectedOffset):"none")+
                        " privateFrames="+(report.privateFrames?
                            std::string(report.privateFrames->status==ale::CatalogFrameStatus::Passed?"PASS":"REJECTED"):
                            "NOT-ATTEMPTED")+
                        "; existing named gate, no native graph writes");
                }
                // Keep legacy single-object diagnostic; multi-object
                // resources never authorize native playback.
                if(collection.complete()&&collection.objects==1){
                    const auto& skeleton=*collection.entries.front().skeleton;
                    const auto evidence=ale::CheckSkeletonEvidence(asset,skeleton);
                    auto step=ale::AdvanceNamedSkeletonPlayback(asset,skeleton,0,asset.clip.duration*.5,false);
                    Log("HKX live stage 173: "+std::string(step?"PASS":"INCONCLUSIVE")+
                        " catalog ID="+std::to_string(id)+" path="+path+
                        " skeleton="+skeleton.name+" bones="+std::to_string(skeleton.reference.size())+
                        " floatSlots="+std::to_string(skeleton.referenceFloats.size())+
                        " evidence="+ale::SkeletonEvidenceName(evidence)+
                        "; portable pose only, no native publication");
                }else Log("HKX live stage 173: SKIP resource rig role unresolved path="+path);
            }catch(const std::exception& ex){
                Log(std::string("HKX live stage 173: INCONCLUSIVE skeleton read exception: ")+ex.what());
            }
        }
        // Resource fallback (or unscaled-only data) does not complete the
        // requested live animation-skeleton diagnostic.
        return graphSkeleton.has_value()&&snapshot.source=="animation";
    }
    void PollCatalogSkeleton(){
        if(!skeletonRetryPending.load(std::memory_order_acquire)||!skeletonRetry.payload())return;
        auto payload=skeletonRetry.payload();
        bool current=false;
        {std::scoped_lock lock(producerMutex);current=producerCatalog==payload->catalog;}
        if(!current||!payload->offlinePlayback){
            Log("HKX live stage 174: STOP catalog changed or decoded asset unavailable");
            ClearSkeletonRetry();return;
        }
        auto attempt=skeletonRetry.poll(ProbeClock::now());
        if(!attempt)return;
        const bool completed=SampleCatalogSkeleton(payload,attempt->final);
        switch(skeletonRetry.finish(completed,attempt->final)){
            case ale::SkeletonRetryDisposition::Release:
                skeletonRetryPending.store(false,std::memory_order_release);
                Log("HKX live stage 174: STOP animation snapshot diagnostic completed attempts="+std::to_string(attempt->number));
                break;
            case ale::SkeletonRetryDisposition::Park:
                skeletonRetryPending.store(false,std::memory_order_release);
                Log("HKX live stage 174: PARK budget exhausted attempts="+std::to_string(attempt->number)+
                    " epoch="+std::to_string(skeletonRetry.epoch())+"; private asset retained until next load");
                break;
            case ale::SkeletonRetryDisposition::Continue:break;
        }
    }
    void SampleCatalogOfflinePlayback(const std::shared_ptr<const CatalogPayload>& payload){
        if(!payload||!payload->offlinePlayback){
            Log("HKX live stage 172: SKIP portable decoder unavailable; native playback unchanged");
            return;
        }
        const auto& clip=*payload->offlinePlayback;
        auto first=clip.advance(0,clip.clip.duration*.5,false);
        auto wrap=clip.advance(clip.clip.duration*.75,clip.clip.duration*.5,true);
        const bool ok=first&&wrap&&wrap->loops==1&&
            first->pose.transforms.size()==payload->pack.tracks&&
            wrap->pose.transforms.size()==payload->pack.tracks&&
            first->pose.floats.size()==payload->pack.floatTracks&&
            wrap->pose.floats.size()==payload->pack.floatTracks;
        Log("HKX live stage 172: "+std::string(ok?"PASS":"INCONCLUSIVE")+
            " catalog ID="+std::to_string(payload->id)+
            " portable pose tracks="+std::to_string(first?first->pose.transforms.size():0)+
            " frames="+std::to_string(clip.clip.frames)+
            " annotations="+std::to_string(clip.annotations.eventCount)+
            " motion="+std::to_string(bool(clip.motion))+
            "; sampled privately, no skeleton or engine playback claim");
        if(ok){
            ClearSkeletonRetry();
            skeletonRetry.acquire(payload);
            ResumeSkeletonRetry();
            PollCatalogSkeleton();
        }
    }
    ale::BindingLease<CatalogPayload> AcquireCatalogBinding(const std::shared_ptr<const CatalogPayload>& payload){
        if(!payload||!payload->bindingLayout)return {};
        return {payload,*payload->bindingLayout};
    }
    void ProbeCatalogAsset(){
        static std::atomic<bool> attempted{false};
        std::shared_ptr<const ProducerCatalog> catalog;
        {std::scoped_lock lock(producerMutex);catalog=producerCatalog;}
        if(!catalog||catalog->loosePaths.empty()||attempted.exchange(true))return;
        // Read using the retained Windows wide path, never the normalized
        // UTF-8 key as a filesystem path. No native Queue or slot required.
        unsigned attempts=0;
        for(std::size_t i=0;i<catalog->loosePaths.size()&&attempts<24;++i,++attempts){
            try{
                const auto logical=ale::AdditionalIds::fromOrdinal(i,catalog->capacity);
                if(!logical)continue;
                const auto id=*logical;
                auto payload=ResolveCatalogPayload(catalog,id);
                if(!payload)continue;
                Log("HKX live stage 150: PASS catalog ID="+std::to_string(id)+
                    " tracks="+std::to_string(payload->pack.tracks)+
                    " bytes="+std::to_string(payload->pack.bytes.size())+
                    " path="+catalog->names[catalog->nativeCount+i]+
                    "; independent file reconstruction only, no native slot");
                {
                    std::scoped_lock lock(producerMutex,catalogPayloadMutex);
                    if(producerCatalog!=catalog)return;
                    catalogPayload=payload;
                }
                std::shared_ptr<const CatalogPayload> acquired;
                {
                    std::scoped_lock lock(producerMutex,catalogPayloadMutex);
                    if(producerCatalog==catalog&&catalogPayload&&
                        catalogPayload->catalog==catalog&&catalogPayload->id==id)
                        acquired=catalogPayload;
                }
                Log("HKX live stage 159: "+std::string(acquired==payload?"PASS":"INCONCLUSIVE")+
                    " catalog ID resolved to retained independent pack; private data only");
                {
                    std::scoped_lock lock(catalogPayloadMutex);
                    if(catalogPayload==payload)catalogPayload.reset();
                }
                const bool lease=acquired&&acquired->id==id&&
                    acquired->pack.linked&&!acquired->pack.bytes.empty();
                Log("HKX live stage 160: "+std::string(lease?"PASS":"INCONCLUSIVE")+
                    " retained pack lease survives cache removal; no engine ownership");
                const auto binding=AcquireCatalogBinding(acquired);
                Log("HKX live stage 168: "+std::string(binding?"PASS":"SKIP")+
                    " catalog binding structural lease ID="+std::to_string(id)+
                    " blocks="+std::to_string(binding?binding.layout.blocks:0)+
                    "; no decoder invocation or skeleton compatibility claim");
                auto control=ale::CatalogControlView<CatalogPayload>::create(binding);
                const bool prepared=control&&control->linksValid()&&!control->playbackReady();
                Log("HKX live stage 170: "+std::string(prepared?"PASS":"SKIP")+
                    " isolated non-executable control view ID="+std::to_string(id)+
                    "; no native constructor or sampling");
                SampleCatalogOfflinePlayback(acquired);
                Log("HKX live stage 151: SKIP unmatched payload not yet published to native control");
                return;
            }catch(const std::exception& ex){Log(std::string("HKX catalog asset exception: ")+ex.what());}
        }
        Log("HKX live stage 150: INCONCLUSIVE no supported asset in bounded 24-candidate scan");
    }
    void ProbeRejectedAsset(){
        std::optional<RejectedAssetRequest> request;
        {std::scoped_lock lock(rejectedRequestMutex);request.swap(rejectedRequest);}
        if(!request)return;
        const auto& r=*request;
        if(!r.snapshot||!r.inventory)return;
        const auto* key=r.snapshot->entries.resolve(r.rejectionId);
        const auto n=ale::AdditionalIds::ordinal(r.inventoryId,r.inventory->capacity);
        if(!key||!n||*n>=r.inventory->loosePaths.size()||
            r.inventory->nativeCount+*n>=r.inventory->names.size()||
            *key!=r.inventory->names[r.inventory->nativeCount+*n])return;
        auto payload=ResolveCatalogPayload(r.inventory,r.inventoryId);
        bool current=false;
        {std::scoped_lock lock(producerMutex);current=producerCatalog==r.inventory;}
        const bool ok=current&&payload&&payload->id==r.inventoryId;
        const auto binding=ok?AcquireCatalogBinding(payload):ale::BindingLease<CatalogPayload>{};
        Log("HKX live stage 169: "+std::string(binding?"PASS":"SKIP")+
            " rejected asset structural binding lease; no native control publication");
        auto control=ale::CatalogControlView<CatalogPayload>::create(binding);
        Log("HKX live stage 171: "+std::string(control&&control->linksValid()&&!control->playbackReady()?"PASS":"SKIP")+
            " rejected asset control preparation; backend readiness false");
        Log("HKX live stage 166: "+std::string(ok?"PASS":"INCONCLUSIVE")+
            " completed rejection ID="+std::to_string(r.rejectionId)+
            " inventory ID="+std::to_string(r.inventoryId)+
            " generation="+std::to_string(r.snapshot->generation)+
            " private payload bytes="+std::to_string(payload?payload->pack.bytes.size():0)+
            "; no native publication");
    }
    void TryProbeLoad(bool usePandora) {
        if (!nativeEnabled) return;
        try{ProbeRejectedAsset();ProbeCatalogAsset();}catch(...){} 
        const auto ini=fs::absolute("Data/SKSE/Plugins/AnimationLimitExtender.ini");
        if (::GetPrivateProfileIntW(L"Experimental",L"EnableNativeQueueProbe",1,ini.c_str())!=1) return;
        if (!previousActivate.load(std::memory_order_acquire)) return;
        const int originalCount=originalNameCount.load(std::memory_order_acquire);
        const int registeredCount=registeredNameCount.load(std::memory_order_acquire);
        if (originalCount<=0 || registeredCount<originalCount || registeredCount>65534) return;
        auto* player=RE::PlayerCharacter::GetSingleton();
        RE::BSTSmartPointer<RE::BSAnimationGraphManager> manager;
        if (!player || !player->GetAnimationGraphManager(manager) || !manager) return;
        RE::BSSpinLockGuard guard(manager->GetRuntimeData().updateLock);
        for (const auto& graph:manager->graphs) {
            if (!graph || _stricmp(graph->projectName.c_str(),"DefaultFemale")!=0) continue;
            auto* setup=graph->characterInstance.setup.get();
            auto* data=setup?setup->data.get():nullptr;
            auto* strings=data?data->stringData.get():nullptr;
            if (!strings) continue;
            const auto addr=reinterpret_cast<std::uintptr_t>(strings);
            std::uintptr_t array=0;
            std::int32_t count=0;
            if (!ReadValue(addr+0x30,array) || !array ||
                !ReadValue(addr+0x38,count) || count<registeredCount || count>65534) continue;
            // The native registration callback captured the pre/post OAR
            // boundaries. Pick an ordinary locomotion/idle HKX, not paired,
            // synchronized, attack, or scene animations. No name-table writes.
            int index=-1;
            std::string name;
            ale::BindingObservation observation{};
            const auto character=reinterpret_cast<std::uintptr_t>(&graph->characterInstance);
            const auto choose=[&](int begin,int end,bool original) {
                unsigned preflightAttempts=0;
                int fallback=-1;
                std::string fallbackName;
                ale::BindingObservation fallbackObservation{};
                for (int i=begin;i<end;++i) {
                    std::uintptr_t raw=0;
                    std::string current;
                    if (!ReadValue(array+8ULL*i,raw) || !raw ||
                        !ReadSmallString(raw & ~std::uintptr_t{1},current)) continue;
                    auto lower=current;
                    std::transform(lower.begin(),lower.end(),lower.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
                    const auto slash=lower.find_last_of("/\\");
                    const auto file=lower.substr(slash==std::string::npos?0:slash+1);
                    if (file!="mt_idle.hkx" && file!="mt_walkforward.hkx" && file!="mt_runforward.hkx") continue;
                    const bool replacement=lower.find("openanimationreplacer")!=std::string::npos ||
                        lower.find("dynamicanimationreplacer")!=std::string::npos;
                    if (original==replacement) continue;
                    ale::BindingObservation candidate{};
                    LoaderBindingSnapshot(character,static_cast<std::uint16_t>(i),&candidate);
                    if (!candidate.set || !candidate.wrapper ||
                        (candidate.state!=ale::Residency::absent && candidate.state!=ale::Residency::resident)) continue;
                    if(preflightAttempts>=24)break;
                    ++preflightAttempts;
                    bool compatible=false,hasMotion=false;
                    try {compatible=PreflightIndependentCandidate(current,&hasMotion);}catch(...){}
                    Log("HKX binding stage 60: "+std::string(compatible?"PASS":"SKIP")+
                        " candidate="+std::to_string(i)+" attempt="+std::to_string(preflightAttempts)+
                        " path="+current+"; file preflight only");
                    if(!compatible)continue;
                    if(hasMotion&&candidate.state==ale::Residency::absent){
                        Log("HKX live stage 113: PASS root motion candidate="+current);
                        index=i; name=current; observation=candidate; return true;
                    }
                    if(fallback<0||(candidate.state==ale::Residency::absent&&fallbackObservation.state!=ale::Residency::absent)){
                        fallback=i;fallbackName=current;fallbackObservation=candidate;
                    }
                }
                if (fallback>=0) { Log("HKX live stage 113: SKIP no absent root-motion candidate in bounded scan; fallback"); index=fallback; name=fallbackName; observation=fallbackObservation; return true; }
                return false;
            };
            if (liveReload) {
                index=verifiedProbeIndex.load(std::memory_order_acquire);
                std::uintptr_t raw=0;
                if (character!=probeCharacter || index<0 || index>=count ||
                    !ReadValue(array+8ULL*index,raw) || !raw ||
                    !ReadSmallString(raw & ~std::uintptr_t{1},name) ||
                    _stricmp(name.c_str(),probeName.c_str())!=0) {
                    Log("Live probe: reload graph/name changed; skipped");
                    livePhase=LivePhase::failed; return;
                }
                LoaderBindingSnapshot(character,static_cast<std::uint16_t>(index),&observation);
                if (observation.set!=probeSet || observation.wrapper!=probeWrapper ||
                    (observation.state!=ale::Residency::absent && observation.state!=ale::Residency::resident)) {
                    Log("Live probe: reload wrapper identity changed; skipped");
                    livePhase=LivePhase::failed; return;
                }
                Log("Live probe: reload same path/index; new independent request");
            } else if (!(usePandora?choose(0,originalCount,true):choose(originalCount,registeredCount,false))) {
                Log("Live probe: no eligible "+std::string(usePandora?"original/Pandora-table":"OAR replacement")+" animation; skipped");
                livePhase=LivePhase::failed; return;
            }
            probeName=name;
            verifiedProbeIndex.store(index,std::memory_order_release);
            Log("Live probe: source="+std::string(usePandora?"original/Pandora-table":"OAR replacement")+
                " index="+std::to_string(index)+" path="+name+
                " initial="+(observation.state==ale::Residency::resident?"resident":"absent"));
            // CommonLibSSE-NG newer header GetSingleton: RELOCATION_ID(520994,407512).
            // v3.7.0 lacks this accessor; resolve AE global and validate actual vtable.
            const REL::Relocation<std::uintptr_t> singleton{REL::ID(407512)};
            std::uintptr_t loaderAddress=0, table=0, queue=0, unload=0;
            const REL::Relocation<std::uintptr_t> expectedTable{RE::VTABLE_AnimationFileManagerSingleton[0]};
            if (!ReadValue(singleton.address(),loaderAddress) || !loaderAddress ||
                !ReadValue(loaderAddress,table) || table!=expectedTable.address()) {
                Log("Native queue probe: singleton unavailable or vtable mismatch; skipped"); return;
            }
            auto* loader=reinterpret_cast<RE::AnimationFileManagerSingleton*>(loaderAddress);
            if (!ReadValue(table+8,queue) || !ReadValue(table+24,unload) ||
                !ExecutableInModule(queue,::GetModuleHandleW(L"AnimationInjector.dll")) ||
                !ExecutableInModule(unload,::GetModuleHandleW(L"AnimationInjector.dll"))) {
                Log("Native queue probe: unknown loader chain; skipped"); return;
            }
            livePhase=LivePhase::running;
            liveSuiteStarted=true;
            Log("Live probe suite: running "+std::string(usePandora?"original/Pandora-table":"OAR"));
            // Each source uses distinct process-lifetime dummy/context storage.
            // OAR's preloader submits an index-only dummy. Full-sized, aligned
            // persistent storage avoids dangling stack addresses; never invoke
            // Load or virtual clip methods on this storage.
            CurrentProbeStorage().index=static_cast<std::uint16_t>(index);
            // Match OAR's index-only preload ABI without constructing a C++
            // hkbContext (v3.7.0 leaves hkbGeneratorOutputListener incomplete).
            // Full-sized zeroed storage; only the character field is populated.
            // No hkRefPtr constructors/destructors or virtual context methods.
            CurrentProbeContext().character=&graph->characterInstance;
            const auto& ctx=*reinterpret_cast<const RE::hkbContext*>(&CurrentProbeContext());
            auto* clip=reinterpret_cast<RE::hkbClipGenerator*>(&CurrentProbeStorage());
            const auto result=reinterpret_cast<FileFn>(queue)(loader,ctx,clip,nullptr);
            Log("Native queue probe: virtualID="+std::to_string(kProbeVirtualId+activeLiveProbe)+
                " cycle="+std::string(liveReload?"reload":"initial")+" nativeIndex="+std::to_string(index)+" result="+std::to_string(result)+
                " userData="+std::to_string(CurrentProbeStorage().userData));
            probeSet=observation.set;
            probeWrapper=observation.wrapper;
            probeCharacter=reinterpret_cast<std::uintptr_t>(CurrentProbeContext().character);
            probeLoaderAddress=loaderAddress;
            probeOwnReference=(result==0 || result==1);
            // Queue=1 means a resident acquisition, not necessarily a newly
            // loaded file. Check the exact slot immediately rather than wait
            // for another activation (the observer may be buried in the chain).
            ale::BindingObservation afterQueue{};
            const auto afterText=LoaderBindingSnapshot(probeCharacter,CurrentProbeStorage().index,&afterQueue);
            Log("Native queue probe: after Queue {"+afterText+"}; userData="+
                std::to_string(CurrentProbeStorage().userData));
            if (afterQueue.set!=probeSet || afterQueue.wrapper!=probeWrapper ||
                afterQueue.state==ale::Residency::unknown) {
                Log("Native queue probe: identity or binding unreadable; retained; no reuse authorized");
                livePhase=LivePhase::failed; return;
            }
            if (afterQueue.state==ale::Residency::resident && result==1 && (CurrentProbeStorage().userData==4 || CurrentProbeStorage().userData==12)) {
                Log("Native queue probe: resident after Queue; Load not necessary; no reuse authorized");
                ReleaseLiveProbe(afterQueue);
                return;
            }
            // OAR FakeClipGenerator::Update calls Load only with userData==8
            // (pending state). Do not force Load on a Queue=1/userData=4 clip:
            // this can be an acquired reference without a pending request.
            std::uintptr_t loadEntry=0;
            if (result==0 && CurrentProbeStorage().userData==8 &&
                ReadValue(table+16,loadEntry) &&
                ExecutableInModule(loadEntry,::GetModuleHandleW(L"AnimationInjector.dll"))) {
                // One bounded attempt using the same persistent dummy and
                // context. OAR uses a fake clip for this exact pending-state
                // Load path. No native activation or synthetic vtable.
                const bool loaded=reinterpret_cast<LoadFn>(loadEntry)(loader,ctx,clip,nullptr);
                ale::BindingObservation afterLoad{};
                const auto loadText=LoaderBindingSnapshot(probeCharacter,CurrentProbeStorage().index,&afterLoad);
                Log("Native queue probe: Load result="+std::to_string(loaded)+
                    " userData="+std::to_string(CurrentProbeStorage().userData)+" binding={"+loadText+"}");
                if (afterLoad.set==probeSet && afterLoad.wrapper==probeWrapper &&
                    afterLoad.state==ale::Residency::resident && loaded) {
                    Log("Native queue probe: resident after Load; no reuse authorized");
                    ReleaseLiveProbe(afterLoad);
                    return;
                }
            } else {
                Log("Native queue probe: Load skipped (not a verified pending request or unknown owner)");
            }
            probePending=true;
            probeDeadline=ProbeClock::now()+std::chrono::seconds(90);
            nextProbeTick.store(0,std::memory_order_relaxed);
            probeWatching.store(true,std::memory_order_release);
            if (result==0 && CurrentProbeStorage().userData==8) {
                probeRetryActive.store(true,std::memory_order_release);
                Log("Native queue probe: bounded retry enabled (250ms, 90s)");
            } else {
                Log("Native queue probe: no verified pending state; retained without retry");
                StopProbeRetry();
                {std::scoped_lock lock(lifecycleMutex);for(auto& ticket:lifecycleTickets)ticket={};diagnosticLeaseReady.store(false,std::memory_order_release);diagnosticLease.reset();}
            }
            return;
        }
    }


    // All retries execute on the main thread, using the same graph lock and
    // persistent Queue storage. No repeated Queue or forced Unload.
    void PollProbeLoad() {
        if (!probePending || !probeRetryActive.load(std::memory_order_acquire)) return;
        if (ProbeClock::now()>=probeDeadline || probePolls>=360) {
            Log("Native queue probe: retry timeout; request retained; no reuse authorized");
            StopProbeRetry(); return;
        }
        auto* player=RE::PlayerCharacter::GetSingleton();
        RE::BSTSmartPointer<RE::BSAnimationGraphManager> manager;
        if (!player || !player->GetAnimationGraphManager(manager) || !manager) {
            Log("Native queue probe: player graph unavailable; retry stopped");
            StopProbeRetry(); return;
        }
        RE::BSSpinLockGuard guard(manager->GetRuntimeData().updateLock);
        for (const auto& graph:manager->graphs) {
            if (!graph || reinterpret_cast<std::uintptr_t>(&graph->characterInstance)!=probeCharacter) continue;
            if (_stricmp(graph->projectName.c_str(),"DefaultFemale")!=0) break;
            auto* setup=graph->characterInstance.setup.get();
            auto* data=setup?setup->data.get():nullptr;
            auto* strings=data?data->stringData.get():nullptr;
            std::uintptr_t array=0,raw=0;
            std::int32_t count=0;
            std::string name;
            const auto addr=reinterpret_cast<std::uintptr_t>(strings);
            const auto index=CurrentProbeStorage().index;
            if (!strings || index!=verifiedProbeIndex.load(std::memory_order_acquire) ||
                !ReadValue(addr+0x30,array) || !array ||
                !ReadValue(addr+0x38,count) || count<=index || count>65534 ||
                !ReadValue(array+8ULL*index,raw) || !raw ||
                !ReadSmallString(raw & ~std::uintptr_t{1},name) ||
                _stricmp(name.c_str(),probeName.c_str())!=0) break;
            ale::BindingObservation observed{};
            const auto desc=LoaderBindingSnapshot(probeCharacter,index,&observed);
            if (observed.set!=probeSet || observed.wrapper!=probeWrapper ||
                observed.state==ale::Residency::unknown) break;
            if (observed.state==ale::Residency::resident && (CurrentProbeStorage().userData==4 || CurrentProbeStorage().userData==12)) {
                Log("Native queue probe: resident on retry "+desc+"; no reuse authorized");
                ReleaseLiveProbe(observed);
                StopProbeRetry(); return;
            }
            if (CurrentProbeStorage().userData!=8) {
                Log("Native queue probe: pending state changed; retry stopped; "+desc);
                StopProbeRetry(); return;
            }
            const REL::Relocation<std::uintptr_t> singleton{REL::ID(407512)};
            const REL::Relocation<std::uintptr_t> expectedTable{RE::VTABLE_AnimationFileManagerSingleton[0]};
            std::uintptr_t loaderAddress=0,table=0,loadEntry=0;
            if (!ReadValue(singleton.address(),loaderAddress) || !loaderAddress ||
                loaderAddress!=probeLoaderAddress || !ReadValue(loaderAddress,table) ||
                table!=expectedTable.address() || !ReadValue(table+16,loadEntry) ||
                !ExecutableInModule(loadEntry,::GetModuleHandleW(L"AnimationInjector.dll"))) {
                Log("Native queue probe: retry loader chain changed; stopped");
                StopProbeRetry(); return;
            }
            const auto& ctx=*reinterpret_cast<const RE::hkbContext*>(&CurrentProbeContext());
            const bool loaded=reinterpret_cast<LoadFn>(loadEntry)(
                reinterpret_cast<RE::AnimationFileManagerSingleton*>(loaderAddress),
                ctx,reinterpret_cast<RE::hkbClipGenerator*>(&CurrentProbeStorage()),nullptr);
            ++probePolls;
            ale::BindingObservation after{};
            const auto afterText=LoaderBindingSnapshot(probeCharacter,index,&after);
            if (probePolls==1 || probePolls%20==0 || loaded || CurrentProbeStorage().userData!=8)
                Log("Native queue probe: retry="+std::to_string(probePolls)+
                    " Load result="+std::to_string(loaded)+" userData="+
                    std::to_string(CurrentProbeStorage().userData)+" binding={"+afterText+"}");
            if (after.set!=probeSet || after.wrapper!=probeWrapper ||
                after.state==ale::Residency::unknown) break;
            if (after.state==ale::Residency::resident && (CurrentProbeStorage().userData==4 || CurrentProbeStorage().userData==12)) {
                Log("Native queue probe: resident after retry "+afterText+"; no reuse authorized");
                ReleaseLiveProbe(after);
                StopProbeRetry(); return;
            }
            if (loaded || CurrentProbeStorage().userData!=8) {
                Log("Native queue probe: Load completed or state changed without residency; stopped");
                StopProbeRetry();
            }
            return;
        }
        Log("Native queue probe: graph/name/binding identity changed; retry stopped");
        StopProbeRetry();
    }

    // Input events only schedule the work; they do not call Havok under the
    // input event source lock. Coalesce tasks and throttle using monotonic time.
    class ProbeInputSink final : public RE::BSTEventSink<RE::InputEvent*> {
    public:
        RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const*,
            RE::BSTEventSource<RE::InputEvent*>*) override {
            if (!DonorNeedsTick()&&!liveSuiteArmed.load(std::memory_order_acquire)&&!skeletonRetryPending.load(std::memory_order_acquire))
                return RE::BSEventNotifyControl::kContinue;
            const auto now=static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                ProbeClock::now().time_since_epoch()).count());
            auto due=nextProbeTick.load(std::memory_order_relaxed);
            if (now<due || !nextProbeTick.compare_exchange_strong(due,now+250))
                return RE::BSEventNotifyControl::kContinue;
            const auto* tasks=SKSE::GetTaskInterface();
            if (tasks && !probeTaskQueued.exchange(true,std::memory_order_acq_rel)) {
                try {
                    tasks->AddTask([] {
                        try { TickDonor(); PollProbeLoad(); RunLiveProbeSuite(); PollCatalogSkeleton(); }
                        catch (...) { ClearSkeletonRetry(); StopProbeRetry(); liveSuiteArmed.store(false,std::memory_order_release); Log("Live probe suite: exception; stopped"); }
                        probeTaskQueued.store(false,std::memory_order_release);
                    });
                } catch (...) {
                    probeTaskQueued.store(false,std::memory_order_release);
                }
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };
    void InstallProbeInputSink() {
        static ProbeInputSink sink;
        static bool installed=false;
        if (installed || !nativeEnabled) return;
        if (auto* input=RE::BSInputDeviceManager::GetSingleton()) {
            input->AddEventSink(&sink);
            installed=true;
            Log("Native queue probe: retry input sink installed");
        }
    }
    // The suite advances only on main-thread tasks. Disable cross-thread
    // reads of changing probe identities; PollProbeLoad provides residency.
    void ObserveProbeOnActivation(const RE::hkbContext&) {}

    void RunLiveProbeSuite() {
        if (!nativeEnabled || !liveSuiteArmed.load(std::memory_order_acquire) || probePending) return;
        const auto ini=fs::absolute("Data/SKSE/Plugins/AnimationLimitExtender.ini");
        if (::GetPrivateProfileIntW(L"Experimental",L"EnableNativeQueueProbe",1,ini.c_str())!=1) {
            liveSuiteArmed.store(false,std::memory_order_release); return;
        }
        while (nextLiveProbe<2 && !probePending) {
            if (livePhase==LivePhase::running) livePhase=LivePhase::failed;
            if (livePhase==LivePhase::completed && !liveReload) {
                Log("Live probe suite: initial acquire/release completed; scheduling same-index reload");
                liveReload=true;
                livePhase=LivePhase::waiting;
                liveWaitingLogged=false;
                liveReadiness.schedule(ProbeClock::now());
                // Return so reload happens on a later main-thread task, outside the previous graph lock.
                return;
            }
            if (livePhase==LivePhase::completed || livePhase==LivePhase::failed) {
                Log("Live probe suite: "+std::string(activeLiveProbe==0?"OAR":"original/Pandora-table")+
                    (livePhase==LivePhase::completed?" completed (initial + reload requests released; shared slot not reusable)":" failed/inconclusive"));
                liveReload=false;
                ++nextLiveProbe;
                livePhase=LivePhase::waiting;
                liveWaitingLogged=false;
                liveReadiness.schedule(ProbeClock::now());
                continue;
            }
            activeLiveProbe=nextLiveProbe;
            using Readiness=ale::LiveReadinessWindow<ProbeClock>::Decision;
            const auto readiness=liveReadiness.admit(ProbeClock::now());
            if(readiness==Readiness::Inactive||readiness==Readiness::Timeout){
                Log("Live probe suite: readiness timeout/inactive phase="+
                    std::string(activeLiveProbe==0?"OAR":"original/Pandora-table")+
                    " cycle="+std::string(liveReload?"reload":"initial")+
                    " attempts="+std::to_string(liveReadiness.attempts()));
                livePhase=LivePhase::failed;continue;
            }
            if(readiness==Readiness::FirstAttempt)
                Log("Live probe suite: readiness first dispatch delayMs="+
                    std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(
                        liveReadiness.schedulingDelay()).count())+
                    " phase="+std::string(activeLiveProbe==0?"OAR":"original/Pandora-table")+
                    " cycle="+std::string(liveReload?"reload":"initial"));
            if (!liveWaitingLogged) {
                Log("Live probe suite: waiting for "+std::string(activeLiveProbe==0?"OAR":"original/Pandora-table")+" graph");
                liveWaitingLogged=true;
            }
            probeOwnReference=false;
            probeReleased=false;
            probePolls=0;
            if (!liveReload) probeName.clear();
            TryProbeLoad(activeLiveProbe==1);
            if (livePhase==LivePhase::waiting || probePending) return;
        }
        if (nextLiveProbe==2 && !probePending) {
            liveReadiness.cancel();
            liveSuiteArmed.store(false,std::memory_order_release);
            FinishIndependentRegistry();
            Log("Live probe suite: both phases ended; no slot reuse authorized");
        }
    }

    void InstallLoaderObserver() {
        if (!nativeEnabled) return;
        const auto ini = fs::absolute("Data/SKSE/Plugins/AnimationLimitExtender.ini");
        if (::GetPrivateProfileIntW(L"Experimental", L"EnableLoaderObserver", 0, ini.c_str()) != 1) {
            Log("Native loader observer: disabled by configuration"); return;
        }
        const auto injector = ::GetModuleHandleW(L"AnimationInjector.dll");
        if (!injector) { Log("Native loader observer: Injector unavailable; skipped"); return; }
        const REL::Relocation<std::uintptr_t> table{RE::VTABLE_AnimationFileManagerSingleton[0]};
        const auto install = [&]<class Fn>(unsigned slot, std::atomic<Fn>& prior, Fn replacement, const char* label) {
            const auto cell = table.address() + slot * sizeof(void*);
            std::uintptr_t old = 0;
            MEMORY_BASIC_INFORMATION mbi{};
            if (!ReadValue(cell, old) || !old ||
                !::VirtualQuery(reinterpret_cast<const void*>(old), &mbi, sizeof(mbi)) ||
                mbi.State != MEM_COMMIT || mbi.Type != MEM_IMAGE ||
                mbi.AllocationBase != reinterpret_cast<void*>(injector) ||
                (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) ||
                !(mbi.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) {
                Log(std::string("Native loader observer: ") + label + " unknown owner; skipped"); return;
            }
            prior.store(reinterpret_cast<Fn>(old), std::memory_order_release);
            DWORD protection = 0;
            if (!::VirtualProtect(reinterpret_cast<void*>(cell), sizeof(void*), PAGE_READWRITE, &protection)) {
                Log(std::string("Native loader observer: ") + label + " protection failed"); return;
            }
            const auto observed = ::InterlockedCompareExchangePointer(reinterpret_cast<void* volatile*>(cell),
                reinterpret_cast<void*>(replacement), reinterpret_cast<void*>(old));
            DWORD ignored = 0;
            const bool restored = ::VirtualProtect(reinterpret_cast<void*>(cell), sizeof(void*), protection, &ignored) != 0;
            Log(std::string("Native loader observer: ") + label +
                (observed == reinterpret_cast<void*>(old) ? " chained to AnimationInjector" : " changed during install; skipped"));
            if (!restored) Log("Native loader observer: WARNING page protection restore failed");
        };
        install(1, priorQueue, &ObserveFile<true>, "Queue");
        install(2, priorLoad, &ObserveLoad, "Load");
        install(3, priorUnload, &ObserveFile<false>, "Unload");
    }

    // One experimental registration probe. Use the actual native constructor
    // for the tagged Havok string; never reallocate the game's name array.
    using RegistrationFn = void (*)(RE::hkbCharacterStringData*, RE::hkbAnimationBindingSet*,
        void*, RE::hkbBehaviorGraph*, const char*, void*);
    std::atomic<RegistrationFn> priorRegistration{nullptr};
    std::atomic<bool> probeAttempted{false};

    bool ReadSmallString(std::uintptr_t address, std::string& value) {
        value.clear();
        for (std::size_t i=0; i<260; ++i) {
            char c = 0;
            if (!ReadValue(address+i,c)) return false;
            if (!c) return true;
            value.push_back(c);
        }
        return false;
    }

    struct RegistrationScope {
        std::uintptr_t strings=0;
        std::uint64_t generation=0;
        ale::RejectionRegistry rejected;
        ale::ReplacementIdentities sourceCandidates;
        bool sourceTarget=false;
        RegistrationScope* previous=nullptr;
    };
    ale::RejectionSnapshots rejectionSnapshots;
    thread_local RegistrationScope* registrationScope=nullptr;
    // Source-level bridge, not an arbitrary DLL patch. Called synchronously
    // only from the OAR limit branch after its duplicate/hash checks.
    std::uint32_t RecordSourceOverflow(const void* strings,std::uint32_t count,
        std::uint32_t limit,std::uint32_t originalIndex,
        const char* original,std::uint32_t originalLen,
        const char* group,std::uint32_t groupLen,
        const char* asset,std::uint32_t assetLen,std::uint32_t variant) noexcept {
        try{
            static const bool enabled=[]{
                const auto ini=fs::absolute("Data/SKSE/Plugins/AnimationLimitExtender.ini");
                return ::GetPrivateProfileIntW(L"Experimental",L"EnableOarSourceOverflowBridge",0,ini.c_str())==1;
            }();
            auto* scope=registrationScope;
            if(!enabled||!nativeEnabled||!scope||!scope->sourceTarget||!scope->generation||
                scope->strings!=reinterpret_cast<std::uintptr_t>(strings)||
                !limit||limit>65534||count<limit||count>65534||originalIndex>=count||variant>1)return 0;
            std::int32_t observed=0;
            if(!ReadValue(scope->strings+0x38,observed)||observed!=static_cast<std::int32_t>(count))return 0;
            auto copy=[](const char* p,std::uint32_t len,std::string& out){
                if(!p||!len||len>4096)return false;
                out.resize(len);
                SIZE_T got=0;
                return ::ReadProcessMemory(::GetCurrentProcess(),p,out.data(),len,&got)&&got==len&&
                    out.find(char{0})==std::string::npos&&out.find(char{10})==std::string::npos&&
                    out.find(char{13})==std::string::npos;
            };
            ale::ReplacementIdentity candidate;
            candidate.originalIndex=static_cast<std::uint16_t>(originalIndex);
            candidate.variant=variant!=0;
            if(!copy(original,originalLen,candidate.originalPath)||
                !copy(group,groupLen,candidate.groupPath)||!copy(asset,assetLen,candidate.assetPath))return 0;
            candidate.assetPath=NormalizeProducerPath(std::move(candidate.assetPath));
            if(candidate.assetPath.empty()||scope->sourceCandidates.size()>=ale::AdditionalIds::defaultCapacity)return 0;
            const auto id=scope->rejected.record(candidate.assetPath);
            if(!id)return 0;
            scope->sourceCandidates.insert(std::move(candidate));
            try { if(scope->sourceCandidates.size()<=8)
                Log("HKX live stage 167: OBSERVED source overflow captured ID="+std::to_string(*id)+
                    " generation="+std::to_string(scope->generation)+"; native replacement skipped, not playable");
            }catch(...){}
            return *id;
        }catch(...){return 0;}
    }
    // One owned snapshot of a completed target-project registration. Read-only
    // capture using the same validated name reader as the existing catalog.
    std::mutex registrationIdentityMutex;
    std::shared_ptr<const ale::RegistrationIdentityLedger> registrationIdentity;
    std::optional<std::vector<std::string>> CopyRegistrationNames(
        RE::hkbCharacterStringData* strings) {
        if(!strings)return {};
        const auto addr=reinterpret_cast<std::uintptr_t>(strings);
        std::uintptr_t data=0,vt=0;
        std::int32_t count=0;
        const REL::Relocation<std::uintptr_t> type{RE::hkbCharacterStringData::VTABLE[0]};
        if(!ReadValue(addr,vt)||vt!=type.address()||!ReadValue(addr+0x30,data)||
           !ReadValue(addr+0x38,count)||count<=0||count>65534||!data)return {};
        std::vector<std::string> out;
        out.reserve(static_cast<std::size_t>(count));
        for(std::int32_t i=0;i<count;++i){
            std::uintptr_t raw=0;std::string name;
            if(!ReadValue(data+8ULL*i,raw)||!raw||
               !ReadSmallString(raw&~std::uintptr_t{1},name)||name.empty())return {};
            out.push_back(std::move(name));
        }
        std::uintptr_t again=0;std::int32_t n=0;
        if(!ReadValue(addr+0x30,again)||again!=data||!ReadValue(addr+0x38,n)||n!=count)return {};
        return out;
    }
    std::atomic<std::uint64_t> registrationGeneration{0};
    void RegistrationProbe(RE::hkbCharacterStringData* strings, RE::hkbAnimationBindingSet* set,
        void* loader, RE::hkbBehaviorGraph* graph, const char* path, void* annotations) {
        auto original = priorRegistration.load(std::memory_order_acquire);
        int before = 0;
        std::string snapshotProject,snapshotDirectory;
        std::uint64_t completedGeneration=0;
        std::optional<std::vector<std::string>> originalNames;
        try {
            std::string project, directory;
            std::uintptr_t name = 0, vt = 0;
            const auto addr = reinterpret_cast<std::uintptr_t>(strings);
            const REL::Relocation<std::uintptr_t> stringType{RE::hkbCharacterStringData::VTABLE[0]};
            const bool validStrings = strings && ReadValue(addr,vt) && vt==stringType.address();
            const bool validProject = validStrings && ReadValue(addr+0xa0,name) && name &&
                ReadSmallString(name & ~std::uintptr_t{1},project);
            const bool validPath = path && ReadSmallString(reinterpret_cast<std::uintptr_t>(path),directory);
            std::string normalized;
            for (char c : directory) {
                if (c=='/') c='\\';
                if (c=='\\' && !normalized.empty() && normalized.back()=='\\') continue;
                normalized.push_back(c);
            }
            while (!normalized.empty() && normalized.back()=='\\') normalized.pop_back();
            static std::atomic<unsigned> calls{0};
            const auto callNumber=calls.fetch_add(1,std::memory_order_relaxed);
            if (callNumber<32 || (validProject && _stricmp(project.c_str(),"DefaultFemale")==0)) {
                Log("Registration probe: callback="+std::to_string(callNumber)+
                    " project="+(validProject?project:"<unreadable>")+
                    " path="+(validPath?directory:"<unreadable>"));
            }
            const bool targetProject=validProject && _stricmp(project.c_str(),"DefaultFemale")==0;
            const bool targetPath=validPath && _stricmp(normalized.c_str(),R"(Actors\Character)")==0;
            if (targetProject && !targetPath) Log("Registration probe: DefaultFemale path guard rejected: "+normalized);
            if(targetProject&&targetPath){snapshotProject="DefaultFemale";snapshotDirectory=R"(Actors\Character)";}
            if (targetProject && targetPath && set && !probeAttempted.exchange(true)) {
                const auto& names=*reinterpret_cast<const RE::hkArray<RE::hkStringPtr>*>(addr+0x30);
                if (names.data() && names.size()>0 && names.size()<65534) {
                    before=names.size();
                    originalNames=CopyRegistrationNames(strings);
                }
            }
        } catch (...) {}
        {
            RegistrationScope scope;
            scope.strings=reinterpret_cast<std::uintptr_t>(strings);
            scope.sourceTarget=!snapshotProject.empty()&&!snapshotDirectory.empty();
            scope.generation=registrationGeneration.fetch_add(1,std::memory_order_relaxed)+1;
            scope.previous=registrationScope;
            struct Restore {
                RegistrationScope* previous;
                ~Restore(){registrationScope=previous;}
            } restore{registrationScope};
            registrationScope=&scope;
            original(strings,set,loader,graph,path,annotations);
            completedGeneration=scope.generation;
            if(scope.rejected.size())try {
                auto snap=std::make_shared<ale::RejectionSnapshots::Snapshot>(
                    ale::RejectionSnapshots::Snapshot{scope.generation,snapshotProject,snapshotDirectory,std::move(scope.rejected),std::move(scope.sourceCandidates)});
                const bool published=rejectionSnapshots.publish(snap);
                const auto lease=rejectionSnapshots.acquire(snapshotProject,snapshotDirectory,scope.generation);
                Log("HKX live stage 164: "+std::string(published&&lease==snap?"PASS":"INCONCLUSIVE")+
                    " completed rejection snapshot generation="+std::to_string(scope.generation)+
                    " rejected="+std::to_string(snap->entries.size())+
                    "; no native publication");
                // Correlate only after the callback returns. A fatal OAR
                // path cannot produce a completed snapshot.
            } catch(...) {}
        }
        if (before>0) {
            try {
                const auto addr=reinterpret_cast<std::uintptr_t>(strings);
                const auto& names=*reinterpret_cast<const RE::hkArray<RE::hkStringPtr>*>(addr+0x30);
                std::uintptr_t vt=0;
                std::int32_t count=0;
                const auto a=reinterpret_cast<std::uintptr_t>(set);
                const REL::Relocation<std::uintptr_t> setType{RE::hkbAnimationBindingSet::VTABLE[0]};
                if (ReadValue(a,vt) && vt==setType.address() &&
                    ReadValue(a+0x18,count) && count==names.size() &&
                    count>=before && count<=65534) {
                    // Build an independent producer-side catalog from the real
                    // registration callback. IDs are 32-bit and do not replace
                    // existing native IDs; names are copied, no graph pointers retained.
                    std::vector<std::string> catalog;
                    catalog.reserve(static_cast<std::size_t>(count));
                    unsigned unreadable=0;
                    for(int i=0;i<count;++i){
                        std::string value;
                        std::uintptr_t raw=0;
                        if(!ReadValue(reinterpret_cast<std::uintptr_t>(names.data())+8ULL*i,raw)||
                            !raw||!ReadSmallString(raw&~std::uintptr_t{1},value))++unreadable;
                        catalog.push_back(std::move(value));
                    }
                    // Test the 32-bit catalog using a distinct namespace above
                    // the native cap. This does not recover rejected OAR names.
                    constexpr std::uint32_t first=65536;
                    const std::uint32_t last=first+static_cast<std::uint32_t>(catalog.size())-1;
                    auto lookup=[&](std::uint32_t id)->const std::string*{
                        if(id<first||id-first>=catalog.size())return nullptr;
                        return &catalog[id-first];
                    };
                    if(!unreadable&&originalNames&&originalNames->size()==static_cast<std::size_t>(before))try{
                        auto ledger=std::make_shared<ale::RegistrationIdentityLedger>(
                            ale::RegistrationIdentityLedger{completedGeneration,snapshotProject,snapshotDirectory,
                                std::move(*originalNames),catalog});
                        const auto appended=ledger->appendedCount();
                        if(appended){
                            std::scoped_lock lock(registrationIdentityMutex);
                            registrationIdentity=ledger;
                        }
                        Log("Registration identities: "+std::string(appended?"APPEND":"UNVERIFIED")+
                            " before="+std::to_string(ledger->before.size())+
                            " after="+std::to_string(ledger->after.size())+
                            " appended="+std::to_string(appended.value_or(0))+
                            "; callback boundary only, no producer attribution or native extension");
                    }catch(...){}
                    const bool catalogOK=!unreadable&&lookup(first)&&lookup(last)&&
                        !lookup(static_cast<std::uint16_t>(last))&&!lookup(last+1)&&
                        *lookup(first)==catalog.front()&&*lookup(last)==catalog.back();
                    Log("HKX live stage 120: "+std::string(catalogOK?"PASS":"INCONCLUSIVE")+
                        " producer catalog native names="+std::to_string(catalog.size())+
                        " unreadable="+std::to_string(unreadable)+" first="+std::to_string(first)+
                        " last="+std::to_string(last)+"; audit only, no overflow producer interception");
                    if(catalogOK)try{PublishProducerCatalog(std::move(catalog));}
                    catch(const std::exception& ex){Log(std::string("HKX live stage 146: INCONCLUSIVE catalog exception: ")+ex.what());}
                    catch(...){Log("HKX live stage 146: INCONCLUSIVE unknown catalog exception");}
                    if(catalogOK)try{
                        const auto snapshot=rejectionSnapshots.acquire(snapshotProject,snapshotDirectory,completedGeneration);
                        std::shared_ptr<const ProducerCatalog> inventory;
                        {std::scoped_lock lock(producerMutex);inventory=producerCatalog;}
                        if(snapshot&&inventory){
                            std::size_t matched=0,native=0,missing=0;
                            for(std::size_t n=0;n<snapshot->entries.size();++n){
                                const auto id=ale::AdditionalIds::fromOrdinal(n);
                                const auto* key=id?snapshot->entries.resolve(*id):nullptr;
                                if(!key){++missing;continue;}
                                const auto it=inventory->ids.find(*key);
                                if(it==inventory->ids.end()){++missing;continue;}
                                const auto ordinal=ale::AdditionalIds::ordinal(it->second,inventory->capacity);
                                if(!ordinal){++native;continue;}
                                if(*ordinal>=inventory->loosePaths.size()){++missing;continue;}
                                ++matched;
                                if(matched==1){
                                    std::scoped_lock lock(rejectedRequestMutex);
                                    rejectedRequest=RejectedAssetRequest{snapshot,inventory,*id,it->second};
                                }
                            }
                            Log("HKX live stage 165: OBSERVED completed rejection-to-inventory join matched="+
                                std::to_string(matched)+" native="+std::to_string(native)+
                                " missing="+std::to_string(missing)+"; no playable binding");
                        }else Log("HKX live stage 165: SKIP no completed rejection snapshot");
                    }catch(...){}
                    const auto producer=reinterpret_cast<std::uintptr_t>(original);
                    const auto oarModule=::GetModuleHandleW(L"OpenAnimationReplacer.dll");
                    std::uintptr_t resolved=producer;
                    std::array<std::uintptr_t,8> visited{};
                    unsigned hops=0;
                    for(;hops<visited.size()&&resolved;++hops){
                        if(ExecutableInModule(resolved,oarModule))break;
                        if(std::find(visited.begin(),visited.begin()+hops,resolved)!=visited.begin()+hops)break;
                        visited[hops]=resolved;
                        MEMORY_BASIC_INFORMATION info{};
                        if(!::VirtualQuery(reinterpret_cast<const void*>(resolved),&info,sizeof(info))||
                            info.State!=MEM_COMMIT||(info.Protect&(PAGE_GUARD|PAGE_NOACCESS))||
                            !(info.Protect&(PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY)))break;
                        std::array<unsigned char,14> bytes{};
                        if(!ReadValue(resolved,bytes))break;
                        std::uintptr_t next=0;std::int32_t rel=0;
                        if(bytes[0]==0xe9){std::memcpy(&rel,bytes.data()+1,4);next=resolved+5+static_cast<std::intptr_t>(rel);}
                        else if(bytes[0]==0xff&&bytes[1]==0x25){std::memcpy(&rel,bytes.data()+2,4);ReadValue(resolved+6+static_cast<std::intptr_t>(rel),next);}
                        else if(bytes[0]==0x48&&bytes[1]==0xb8&&bytes[10]==0xff&&bytes[11]==0xe0)std::memcpy(&next,bytes.data()+2,8);
                        else if(bytes[0]==0x49&&bytes[1]==0xbb&&bytes[10]==0x41&&bytes[11]==0xff&&bytes[12]==0xe3)std::memcpy(&next,bytes.data()+2,8);
                        Log("HKX producer trampoline hop="+std::to_string(hops)+" entry="+std::to_string(resolved)+" next="+std::to_string(next));
                        if(!next||next==resolved)break;
                        resolved=next;
                    }
                    const bool oarProducer=ExecutableInModule(resolved,oarModule);
                    Log("HKX live stage 135: "+std::string(oarProducer?"PASS":"INCONCLUSIVE")+
                        " producer resolved="+std::to_string(resolved)+" hops="+std::to_string(hops));
                    if(oarProducer)Log("HKX live stage 136: OBSERVED OAR callback RVA="+
                        std::to_string(resolved-reinterpret_cast<std::uintptr_t>(oarModule))+
                        "; inner append/rejection path not intercepted");
                    else Log("HKX live stage 136: SKIP producer target unresolved");
                    if(oarProducer){
                        Log("HKX live stage 137: OBSERVED OAR callback machine code follows");
                        for(std::size_t off=0;off<0x600;off+=16){
                            std::array<unsigned char,16> bytes{};
                            if(!ExecutableInModule(resolved+off,oarModule)||
                                !ExecutableInModule(resolved+off+15,oarModule)||!ReadValue(resolved+off,bytes))break;
                            std::ostringstream line;line<<"OAR producer +"<<std::hex<<std::setw(4)<<std::setfill('0')<<off<<":";
                            for(auto byte:bytes)line<<" "<<std::setw(2)<<static_cast<unsigned>(byte);
                            Log(line.str());
                        }
                    }
                    if(oarProducer&&resolved-reinterpret_cast<std::uintptr_t>(oarModule)==0x93510){
                        constexpr std::array<unsigned char,5> expected{0xe8,0x14,0x42,0x04,0x00};
                        std::array<unsigned char,5> actual{};
                        if(ReadValue(resolved+0x77,actual)&&actual==expected){
                            const auto internal=resolved+0x7c+0x44214;
                            Log("HKX live stage 148: OBSERVED direct producer candidate RVA="+
                                std::to_string(internal-reinterpret_cast<std::uintptr_t>(oarModule)));
                            // Use the x64 unwind entry, not a guessed function length.
                            DWORD64 imageBase=0;
                            const auto entry=::RtlLookupFunctionEntry(static_cast<DWORD64>(internal),&imageBase,nullptr);
                            const auto base=reinterpret_cast<std::uintptr_t>(oarModule);
                            constexpr std::size_t maxCapture=0x10000;
                            const bool bounds=entry&&imageBase==base&&entry->EndAddress>entry->BeginAddress&&
                                base+entry->BeginAddress==internal&&entry->EndAddress-entry->BeginAddress<=maxCapture;
                            Log("HKX live stage 153: "+std::string(bounds?"PASS":"INCONCLUSIVE")+
                                "; exact entry and bounded x64 unwind range required");
                            if(bounds){
                                const std::size_t length=entry->EndAddress-entry->BeginAddress;
                                std::size_t captured=0;
                                Log("OAR unwind range begin RVA="+std::to_string(entry->BeginAddress)+
                                    " end RVA="+std::to_string(entry->EndAddress)+" bytes="+std::to_string(length));
                                for(std::size_t off=0;off<length;off+=16){
                                    const auto count=(std::min)(std::size_t{16},length-off);
                                    std::array<unsigned char,16> bytes{};
                                    bool readable=true;
                                    for(std::size_t j=0;j<count;++j){
                                        if(!ExecutableInModule(internal+off+j,oarModule)||
                                            !ReadValue(internal+off+j,bytes[j])){readable=false;break;}
                                    }
                                    if(!readable)break;
                                    std::ostringstream line;line<<"OAR internal +"<<std::hex<<std::setw(4)<<std::setfill('0')<<off<<":";
                                    for(std::size_t j=0;j<count;++j)line<<" "<<std::setw(2)<<static_cast<unsigned>(bytes[j]);
                                    Log(line.str());
                                    captured+=count;
                                }
                                Log("HKX live stage 154: "+std::string(captured==length?"PASS":"INCONCLUSIVE")+
                                    " captured="+std::to_string(captured)+" expected="+std::to_string(length)+
                                    "; unwind range only; cold fragments may lie outside");
                            }else Log("HKX live stage 154: SKIP no verified unwind bounds");
                            Log("HKX live stage 155: SKIP overflow branch requires instruction-level offline analysis");
                            // Offline disassembly of the v0.9.8 capture supplied these
                            // instruction-boundary call sites. Match all five bytes before use.
                            struct Candidate { std::uint32_t site,target; std::array<unsigned char,5> fingerprint; };
                            constexpr std::array<Candidate,4> candidates{{
                                {0xd7fbe,0x12c4f0,{0xe8,0x2d,0x45,0x05,0x00}},
                                {0xd819b,0x94cb0,{0xe8,0x10,0xcb,0xfb,0xff}},
                                {0xd84a6,0x8ad00,{0xe8,0x55,0x28,0xfb,0xff}},
                                {0xd85e7,0x12d670,{0xe8,0x84,0x50,0x05,0x00}}
                            }};
                            unsigned matched=0,complete=0;
                            std::size_t budget=0x10000;
                            for(const auto& candidate:candidates){
                                if(!bounds||candidate.site<entry->BeginAddress||
                                    candidate.site>=entry->EndAddress||entry->EndAddress-candidate.site<5)continue;
                                const auto site=base+candidate.site;
                                std::array<unsigned char,5> call{};
                                if(!ExecutableInModule(site,oarModule)||!ExecutableInModule(site+4,oarModule)||
                                    !ReadValue(site,call)||call!=candidate.fingerprint)continue;
                                std::int32_t displacement=0;
                                std::memcpy(&displacement,call.data()+1,4);
                                const auto target=site+5+static_cast<std::intptr_t>(displacement);
                                if(target!=base+candidate.target||!ExecutableInModule(target,oarModule))continue;
                                ++matched;
                                DWORD64 targetBase=0;
                                const auto fn=::RtlLookupFunctionEntry(static_cast<DWORD64>(target),&targetBase,nullptr);
                                if(!fn||targetBase!=base||fn->BeginAddress!=candidate.target||
                                    fn->EndAddress<=fn->BeginAddress||fn->EndAddress-fn->BeginAddress>budget){
                                    Log("OAR callee skipped RVA="+std::to_string(candidate.target)+"; no exact bounded unwind range");
                                    continue;
                                }
                                const std::size_t size=fn->EndAddress-fn->BeginAddress;
                                budget-=size;
                                std::size_t read=0;
                                Log("OAR callee begin RVA="+std::to_string(candidate.target)+" bytes="+std::to_string(size));
                                for(std::size_t off=0;off<size;off+=16){
                                    const auto count=(std::min)(std::size_t{16},size-off);
                                    std::array<unsigned char,16> data{};
                                    bool ok=true;
                                    for(std::size_t j=0;j<count;++j){
                                        if(!ExecutableInModule(target+off+j,oarModule)||!ReadValue(target+off+j,data[j])){ok=false;break;}
                                    }
                                    if(!ok)break;
                                    std::ostringstream line;line<<"OAR callee "<<std::hex<<candidate.target<<" +"<<std::setw(4)<<std::setfill('0')<<off<<":";
                                    for(std::size_t j=0;j<count;++j)line<<" "<<std::setw(2)<<static_cast<unsigned>(data[j]);
                                    Log(line.str());
                                    read+=count;
                                }
                                if(read==size)++complete;
                                Log("OAR callee end RVA="+std::to_string(candidate.target)+" captured="+std::to_string(read)+" expected="+std::to_string(size));
                            }
                            Log("HKX live stage 156: "+std::string(matched==candidates.size()?"PASS":"INCONCLUSIVE")+
                                " verified call fingerprints="+std::to_string(matched)+"/4");
                            Log("HKX live stage 157: "+std::string(complete==candidates.size()?"PASS":"INCONCLUSIVE")+
                                " complete callee unwind ranges="+std::to_string(complete)+"/4; read-only");
                            Log("HKX live stage 158: SKIP no proven overflow semantics or native publication");
                        }else Log("HKX live stage 148: SKIP callback call fingerprint mismatch");
                    }
                    // Source-correlated offline mapping for the supplied OAR DLL.
                    // Verify the entire compare/branch and error string reference,
                    // but never patch the limit or infer that a rejection occurred.
                    bool limitSite=false;
                    if(oarModule){
                        const auto base=reinterpret_cast<std::uintptr_t>(oarModule);
                        constexpr std::array<unsigned char,14> expected{
                            0x66,0x44,0x3b,0x35,0xb5,0x75,0x17,0x00,
                            0x0f,0x83,0xe5,0x02,0x00,0x00};
                        constexpr std::array<unsigned char,7> expectedError{
                            0x48,0x8d,0x05,0x17,0xe5,0x0f,0x00};
                        std::array<unsigned char,14> actual{};
                        std::array<unsigned char,7> error{};
                        std::array<char,36> message{};
                        const auto site=base+0x135c2b;
                        const auto errorSite=base+0x135f42;
                        constexpr char expectedMessage[]="array filled to the max! not adding";
                        limitSite=ExecutableInModule(site,oarModule)&&
                            ExecutableInModule(site+expected.size()-1,oarModule)&&
                            ExecutableInModule(errorSite,oarModule)&&
                            ReadValue(site,actual)&&actual==expected&&
                            ReadValue(errorSite,error)&&error==expectedError&&
                            ReadValue(base+0x234460,message)&&
                            std::memcmp(message.data(),expectedMessage,sizeof(expectedMessage))==0;
                        std::uint16_t configured=0;
                        if(limitSite&&ReadValue(base+0x2ad1e8,configured))
                            Log("OAR source-correlated configured limit="+std::to_string(configured));
                    }
                    Log("HKX live stage 161: "+std::string(limitSite?"PASS":"INCONCLUSIVE")+
                        " source-correlated OAR limit compare/branch fingerprint; read-only");
                    Log("HKX live stage 149: SKIP actual overflow rejection event not observed");
                    Log("HKX live stage 128: "+std::string(oarProducer?"OBSERVED":"INCONCLUSIVE")+
                        " OAR producer chain entry="+std::to_string(producer)+
                        " registered delta="+std::to_string(count-before)+
                        "; rejected names not available at post-registration callback");
                    originalNameCount.store(before,std::memory_order_release);
                    registeredNameCount.store(count,std::memory_order_release);
                    Log("Live probe: original/Pandora-table count="+std::to_string(before)+
                        " post-OAR count="+std::to_string(count)+
                        "; no names appended");
                } else Log("Live probe: registration boundaries invalid; skipped");
            } catch (...) {}
        }
    }

    bool ExecutableInModule(std::uintptr_t address, HMODULE owner) {
        MEMORY_BASIC_INFORMATION m{};
        return address && owner && ::VirtualQuery(reinterpret_cast<const void*>(address),&m,sizeof(m)) &&
            m.State==MEM_COMMIT && m.Type==MEM_IMAGE && m.AllocationBase==reinterpret_cast<void*>(owner) &&
            !(m.Protect & (PAGE_GUARD|PAGE_NOACCESS)) &&
            (m.Protect & (PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY));
    }

    // Opt-in observer for the exact supplied OAR binary. The two callers
    // pass MSVC string_view indirectly (pointer, length). The error logger
    // returns its first argument in RAX. Preserve both original call ABIs.
    using OarAddFn=std::uint16_t(*)(void*,const void*,const void*);
    using OarErrorFn=void*(*)(void*,const void*,const void*);
    OarAddFn oarAddOriginal=nullptr;
    OarErrorFn oarErrorOriginal=nullptr;
    std::uintptr_t oarOverflowBase=0;
    struct OarAttempt {
        void* project;
        const void* view;
        OarAttempt* previous;
    };
    thread_local OarAttempt* oarAttempt=nullptr;
    std::uint16_t ObserveOarAdd(void* project,const void* view,const void* hash){
        OarAttempt frame{project,view,oarAttempt};
        struct Scope {
            OarAttempt* previous;
            ~Scope(){oarAttempt=previous;}
        } scope{oarAttempt};
        oarAttempt=&frame;
        return oarAddOriginal(project,view,hash);
    }
    void* ObserveOarLimitError(void* result,const void* message,const void* location){
        try {
            // Only the exact error-branch call site is redirected here.
            // Do not classify a duplicate or an unmatched disk path as rejection.
            struct View { std::uintptr_t data; std::size_t length; } view{};
            std::uintptr_t strings=0;
            std::int32_t count=0;
            std::uint16_t limit=0;
            const auto* attempt=oarAttempt;
            bool verified=attempt&&attempt->project&&attempt->view&&
                ReadValue(reinterpret_cast<std::uintptr_t>(attempt->view),view)&&
                view.data&&view.length>0&&view.length<=4096&&
                ReadValue(reinterpret_cast<std::uintptr_t>(attempt->project)+0x98,strings)&&strings&&
                ReadValue(strings+0x38,count)&&
                ReadValue(oarOverflowBase+0x2ad1e8,limit)&&limit>0&&
                count>=limit&&count<=65534;
            std::string path;
            if(verified){
                path.resize(view.length);
                SIZE_T got=0;
                verified=::ReadProcessMemory(::GetCurrentProcess(),reinterpret_cast<const void*>(view.data),
                    path.data(),path.size(),&got)&&got==path.size()&&
                    path.find(char{0})==std::string::npos&&path.find(char{10})==std::string::npos&&
                    path.find(char{13})==std::string::npos;
            }
            Log("HKX live stage 162: "+std::string(verified?"PASS":"INCONCLUSIVE")+
                " actual OAR limit error path; count="+std::to_string(count)+
                " limit="+std::to_string(limit)+(verified?" path="+path:"; path unavailable"));
            if(verified){
                const auto key=NormalizeProducerPath(path);
                const auto* scope=registrationScope;
                // Scope is established by the enclosing registration callback,
                // and the exact same string-data object must be observed.
                // Never retain or resolve a raw project pointer after return.
                if(!scope||scope->strings!=strings||!scope->generation||key.empty()){
                    Log("HKX live stage 163: INCONCLUSIVE no matching registration scope");
                }else{
                    const auto id=registrationScope->rejected.record(key);
                    const auto* resolved=id?scope->rejected.resolve(*id):nullptr;
                    const bool ok=resolved&&*resolved==key;
                    Log("HKX live stage 163: "+std::string(ok?"PASS":"INCONCLUSIVE")+
                        " rejection scope="+std::to_string(scope->generation)+
                        " local ID="+std::to_string(id.value_or(0))+
                        " unique="+std::to_string(scope->rejected.size())+
                        " path="+key+"; scoped evidence only, no native registration");
                }
            }
        }catch(...){}
        return oarErrorOriginal(result,message,location);
    }
    // Prepare rel32 relay targets in a dedicated page near OAR, rather than
    // using the Skyrim.exe trampoline (which can be outside rel32 reach).
    // Initialization only, opt-in; no hooks installed on mismatch.
    void InstallOarOverflowObserver(){
        static bool attempted=false;
        if(attempted||!nativeEnabled)return;
        attempted=true;
        const auto ini=fs::absolute("Data/SKSE/Plugins/AnimationLimitExtender.ini");
        if(::GetPrivateProfileIntW(L"Experimental",L"EnableOarOverflowObserver",0,ini.c_str())!=1){
            Log("OAR overflow observer: disabled (opt-in)");return;
        }
        const auto mod=::GetModuleHandleW(L"OpenAnimationReplacer.dll");
        if(!mod){Log("OAR overflow observer: module absent");return;}
        const auto base=reinterpret_cast<std::uintptr_t>(mod);
        struct Site {std::uintptr_t rva;std::array<unsigned char,5> bytes;std::uintptr_t target;};
        const std::array<Site,3> sites{{
            {0x12c755,{0xe8,0xc6,0x92,0x00,0x00},reinterpret_cast<std::uintptr_t>(&ObserveOarAdd)},
            {0x12c900,{0xe8,0x1b,0x91,0x00,0x00},reinterpret_cast<std::uintptr_t>(&ObserveOarAdd)},
            {0x135f61,{0xe8,0x9a,0x46,0xff,0xff},reinterpret_cast<std::uintptr_t>(&ObserveOarLimitError)}
        }};
        constexpr std::array<unsigned char,14> compare{
            0x66,0x44,0x3b,0x35,0xb5,0x75,0x17,0x00,0x0f,0x83,0xe5,0x02,0x00,0x00};
        constexpr std::array<unsigned char,12> entry{
            0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x41,0x54,0x41,0x55};
        constexpr std::array<unsigned char,12> logger{
            0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48};
        auto match=[&](std::uintptr_t rva,const auto& expected){
            std::remove_cvref_t<decltype(expected)> actual{};
            return ExecutableInModule(base+rva,mod)&&
                ExecutableInModule(base+rva+expected.size()-1,mod)&&
                ReadValue(base+rva,actual)&&actual==expected;
        };
        if(!match(0x135c2b,compare)||!match(0x135a20,entry)||!match(0x12a600,logger)){
            Log("OAR overflow observer: function fingerprint mismatch");return;
        }
        for(const auto& site:sites)if(!match(site.rva,site.bytes)){
            Log("OAR overflow observer: callsite fingerprint mismatch");return;
        }
        DWORD64 image=0;
        const auto fn=::RtlLookupFunctionEntry(base+0x135a20,&image,nullptr);
        if(!fn||image!=base||fn->BeginAddress!=0x135a20||fn->EndAddress!=0x135f6c){
            Log("OAR overflow observer: unwind mismatch");return;
        }
        SYSTEM_INFO sys{};
        ::GetSystemInfo(&sys);
        const auto gran=static_cast<std::uintptr_t>(sys.dwAllocationGranularity);
        if(!gran)return;
        const auto aligned=base-base%gran;
        void* mem=nullptr;
        // Search a bounded 64 MiB window; allocation failure is nonfatal.
        for(std::uintptr_t delta=gran;delta<=0x4000000&&!mem;delta+=gran){
            for(const auto hint:{aligned+delta,aligned>delta?aligned-delta:std::uintptr_t{0}}){
                if(!hint)continue;
                mem=::VirtualAlloc(reinterpret_cast<void*>(hint),sys.dwPageSize,
                    MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
                if(mem)break;
            }
        }
        if(!mem){Log("OAR overflow observer: near relay allocation unavailable");return;}
        const auto relay=reinterpret_cast<std::uintptr_t>(mem);
        std::array<std::array<unsigned char,5>,3> patches{};
        for(std::size_t i=0;i<sites.size();++i){
            const auto slot=relay+16*i;
            const auto disp=static_cast<std::int64_t>(slot)-static_cast<std::int64_t>(base+sites[i].rva+5);
            if(disp<INT32_MIN||disp>INT32_MAX){
                ::VirtualFree(mem,0,MEM_RELEASE);return;
            }
            std::array<unsigned char,14> stub{0xff,0x25,0,0,0,0};
            std::memcpy(stub.data()+6,&sites[i].target,8);
            std::memcpy(reinterpret_cast<void*>(slot),stub.data(),stub.size());
            patches[i][0]=0xe8;
            const auto d=static_cast<std::int32_t>(disp);
            std::memcpy(patches[i].data()+1,&d,4);
        }
        DWORD previous=0;
        if(!::VirtualProtect(mem,sys.dwPageSize,PAGE_EXECUTE_READ,&previous)||
            !::FlushInstructionCache(::GetCurrentProcess(),mem,sys.dwPageSize)){
            ::VirtualFree(mem,0,MEM_RELEASE);return;
        }
        for(const auto& site:sites)if(!match(site.rva,site.bytes)){
            ::VirtualFree(mem,0,MEM_RELEASE);return;
        }
        oarAddOriginal=reinterpret_cast<OarAddFn>(base+0x135a20);
        oarErrorOriginal=reinterpret_cast<OarErrorFn>(base+0x12a600);
        oarOverflowBase=base;
        // SKSE PostPostLoad initialization only. No live unpatching or
        // branch bypass; retain relay for process lifetime.
        for(std::size_t i=0;i<sites.size();++i){
            const auto address=base+sites[i].rva;
            REL::safe_write(address,patches[i].data(),patches[i].size());
            ::FlushInstructionCache(::GetCurrentProcess(),reinterpret_cast<void*>(address),5);
        }
        Log("OAR overflow observer: installed 3 exact callsites; original error behavior preserved");
    }

    void InstallRegistrationProbe() {
        if (!nativeEnabled || priorRegistration.load(std::memory_order_acquire)) return;
        const auto ini=fs::absolute("Data/SKSE/Plugins/AnimationLimitExtender.ini");
        if (::GetPrivateProfileIntW(L"Experimental",L"EnableRegistrationProbe",1,ini.c_str())!=1) return;
        const auto oar=::GetModuleHandleW(L"OpenAnimationReplacer.dll");
        const REL::Relocation<std::uintptr_t> function{REL::ID(63846)};
        const auto call=function.address()+0x101;
        std::array<unsigned char,5> bytes{};
        if (!ExecutableInModule(call,::GetModuleHandleW(nullptr)) || !ReadValue(call,bytes) || bytes[0]!=0xe8) {
            Log("Registration probe: callsite mismatch; skipped"); return;
        }
        std::int32_t displacement=0;
        std::memcpy(&displacement,bytes.data()+1,4);
        const auto target=call+5+static_cast<std::intptr_t>(displacement);
        std::uintptr_t destination=target;
        // CommonLib 5-byte call targets a 14-byte FF25 absolute jump stub.
        if (!ExecutableInModule(destination,oar)) {
            std::array<unsigned char,6> stub{};
            if (!ReadValue(target,stub) || stub[0]!=0xff || stub[1]!=0x25) {
                Log("Registration probe: unrecognized call target; skipped"); return;
            }
            std::int32_t offset=0;
            std::memcpy(&offset,stub.data()+2,4);
            if (!ReadValue(target+6+static_cast<std::intptr_t>(offset),destination) ||
                !ExecutableInModule(destination,oar)) {
                Log("Registration probe: target not OAR; skipped"); return;
            }
        }
        priorRegistration.store(reinterpret_cast<RegistrationFn>(target),std::memory_order_release);
        auto& trampoline=SKSE::GetTrampoline();
        if (trampoline.free_size()<14) { Log("Registration probe: insufficient trampoline; skipped"); return; }
        std::array<unsigned char,5> verify{};
        if (!ReadValue(call,verify) || verify!=bytes) { Log("Registration probe: call changed; skipped"); return; }
        trampoline.write_call<5>(call,RegistrationProbe);
        Log("Registration probe: installed before OAR; trampoline used="+std::to_string(trampoline.allocated_size()));
    }

    void OnMessage(SKSE::MessagingInterface::Message* msg) {
        if (!msg) return;
        try {
            Log("SKSE message: " + std::to_string(msg->type));
            if (msg->type == SKSE::MessagingInterface::kPreLoadGame) {
                CancelDonor();
                SuspendSkeletonRetry();
                liveReadiness.cancel();
                liveSuiteArmed.store(false,std::memory_order_release);
                StopProbeRetry();
                if (liveSuiteStarted) nextLiveProbe=2;
                else { nextLiveProbe=0; livePhase=LivePhase::waiting; liveWaitingLogged=false; liveReload=false; }
            }
            if (msg->type == SKSE::MessagingInterface::kInputLoaded) InstallProbeInputSink();
            if (msg->type == SKSE::MessagingInterface::kPostLoad) { AuditBoneConverter("PostLoad"); SnapshotNativeCode("PostLoad"); AuditNativeIndexSites("PostLoad"); SKSE::AllocTrampoline(donorEnabled?512:160); InstallNativeReader(); ReportUnsignedSignature("PostLoad"); InstallRegistrationProbe(); }
            if (msg->type == SKSE::MessagingInterface::kPostPostLoad) { InstallRegistrationProbe(); InstallOarOverflowObserver(); }
            if (msg->type == SKSE::MessagingInterface::kDataLoaded) { AuditBoneConverter("DataLoaded"); SnapshotNativeCode("DataLoaded"); AuditNativeIndexSites("DataLoaded"); ReportUnsignedSignature("DataLoaded"); InstallActivationObserver(); InstallDeactivationObserver(); InstallLoaderObserver(); InstallRegistrationProbe(); InstallProbeInputSink(); Scan(); }
            if (nativeEnabled && (msg->type == SKSE::MessagingInterface::kPostLoadGame || msg->type == SKSE::MessagingInterface::kNewGame)) {
                if(donorEnabled) StartDonor();
                if (!donorEnabled && nextLiveProbe<2 && !liveSuiteArmed.load(std::memory_order_acquire)) {
                    liveReadiness.schedule(ProbeClock::now());
                    nextProbeTick.store(0,std::memory_order_relaxed);
                    liveSuiteArmed.store(true,std::memory_order_release);
                }
                const auto epoch=skeletonRetry.epoch();
                if (auto* tasks = SKSE::GetTaskInterface()) tasks->AddTask([epoch] {
                    if(!skeletonRetry.currentTask(epoch))return;
                    try {
                        VerifyActivationObserver(); ReportUnsignedSignature("PostLoadGame");
                        ReportNativeReader(); InspectPlayerGraphs(); InstallProbeInputSink();
                        ResumeSkeletonRetry(); PollCatalogSkeleton(); RunLiveProbeSuite();
                    } catch (const std::exception& e) { Log(std::string("Native inspection error: ") + e.what()); }
                });
            }
        } catch (const std::exception& e) { Log(std::string("Diagnostic error: ") + e.what()); }
    }
}

namespace {
    ale::CooperativeCandidates cooperativeCandidates;
}
extern "C" __declspec(dllexport) std::uint32_t ALE_RecordCandidateV1(
    std::uint32_t kind,const char* project,std::uint32_t projectBytes,
    const char* name,std::uint32_t nameBytes) noexcept {
    return cooperativeCandidates.record(kind,project,projectBytes,name,nameBytes);
}
extern "C" __declspec(dllexport) std::uint32_t ALE_CopyCandidateV1(
    std::uint32_t token,ALECandidateInfoV1* info,char* project,std::uint32_t projectCapacity,
    char* name,std::uint32_t nameCapacity) noexcept {
    return cooperativeCandidates.copy(token,info,project,projectCapacity,name,nameCapacity);
}

extern "C" __declspec(dllexport) std::uint32_t ALE_RecordOarOverflowV1(
    const void* strings,std::uint32_t count,std::uint32_t limit,std::uint32_t originalIndex,
    const char* original,std::uint32_t originalLen,const char* group,std::uint32_t groupLen,
    const char* asset,std::uint32_t assetLen,std::uint32_t variant) noexcept {
    return RecordSourceOverflow(strings,count,limit,originalIndex,original,originalLen,
        group,groupLen,asset,assetLen,variant);
}

SKSEPluginLoad(const SKSE::LoadInterface* skse) {
    if (!skse) return false;
    try {
        SKSE::Init(skse);
        OpenLogs();
        const auto version = skse->RuntimeVersion();
        Log("Runtime: " + std::to_string(version[0]) + "." + std::to_string(version[1]) + "." + std::to_string(version[2]) + "." + std::to_string(version[3]));
        if (version[0] != 1 || (version[1] != 6 && version[1] != 7)) {
            Log("Unsupported runtime family"); return false;
        }
        nativeEnabled = version == REL::Version{1,6,1170,0};
        Log(std::string("Native graph diagnostics: ") + (nativeEnabled ? "enabled (experimental)" : "disabled for unvalidated runtime"));
        const auto ini=fs::absolute("Data/SKSE/Plugins/AnimationLimitExtender.ini");
        donorEnabled=nativeEnabled && ::GetPrivateProfileIntW(L"Experimental",L"EnableIdleDonor",0,ini.c_str())==1;
        Log(donorEnabled?"ALE donor: opt-in; normal queue probe suspended; single native MT_Idle trial":
                         "ALE donor: OFF (default or unvalidated runtime)");
        const auto* messaging = SKSE::GetMessagingInterface();
        const bool registered = messaging && messaging->RegisterListener(OnMessage);
        Log(std::string("Listener registered: ") + (registered ? "yes" : "no"));
        return registered;
    } catch (const std::exception& e) {
        Log(std::string("Initialization error: ") + e.what());
        return false;
    }
}
