#include <SKSE/SKSE.h>
#include <SKSE/Logger.h>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <algorithm>
#include <cctype>
#include <mutex>

namespace fs = std::filesystem;
namespace {
    constexpr std::uint32_t kResearchTarget = 200000;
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
        Log("AnimationLimitExtender 0.1.2 - diagnostics only");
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

    void OnMessage(SKSE::MessagingInterface::Message* msg) {
        if (!msg) return;
        try {
            Log("SKSE message: " + std::to_string(msg->type));
            if (msg->type == SKSE::MessagingInterface::kDataLoaded) Scan();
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
        const auto* messaging = SKSE::GetMessagingInterface();
        const bool registered = messaging && messaging->RegisterListener(OnMessage);
        Log(std::string("Listener registered: ") + (registered ? "yes" : "no"));
        return registered;
    } catch (const std::exception& e) {
        Log(std::string("Initialization error: ") + e.what());
        return false;
    }
}
