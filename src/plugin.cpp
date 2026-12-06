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
    constexpr std::uint32_t kResearchTarget = 200000;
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
        Log("AnimationLimitExtender 0.3.2 - diagnostics only");
        Log("Research target: " + std::to_string(kResearchTarget) + " animations per project; NOT an active engine limit.");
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

    void OnMessage(SKSE::MessagingInterface::Message* msg) {
        if (!msg) return;
        try {
            Log("SKSE message: " + std::to_string(msg->type));
            if (msg->type == SKSE::MessagingInterface::kPostLoad) SnapshotNativeCode("PostLoad");
            if (msg->type == SKSE::MessagingInterface::kDataLoaded) { SnapshotNativeCode("DataLoaded"); Scan(); }
            if (nativeEnabled && (msg->type == SKSE::MessagingInterface::kPostLoadGame || msg->type == SKSE::MessagingInterface::kNewGame)) {
                if (auto* tasks = SKSE::GetTaskInterface()) tasks->AddTask([] { try { InspectPlayerGraphs(); } catch (const std::exception& e) { Log(std::string("Native inspection error: ") + e.what()); } });
            }
        } catch (const std::exception& e) { Log(std::string("Diagnostic error: ") + e.what()); }
    }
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
        const auto* messaging = SKSE::GetMessagingInterface();
        const bool registered = messaging && messaging->RegisterListener(OnMessage);
        Log(std::string("Listener registered: ") + (registered ? "yes" : "no"));
        return registered;
    } catch (const std::exception& e) {
        Log(std::string("Initialization error: ") + e.what());
        return false;
    }
}
