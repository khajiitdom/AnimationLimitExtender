#include <SKSE/SKSE.h>
#include <SKSE/Logger.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <filesystem>
#include <map>
#include <string>
#include <algorithm>
#include <cctype>
#include <memory>
namespace fs = std::filesystem;
static void Scan() {
    std::map<std::string, std::size_t> counts;
    std::error_code ec;
    const fs::path root = "Data/Meshes/Actors";
    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end; it != end && !ec; it.increment(ec)) {
        std::error_code status;
        if (!it->is_regular_file(status)) continue;
        auto ext = it->path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c){ return static_cast<char>(std::tolower(c)); });
        if (ext != ".hkx") continue;
        auto rel = it->path().lexically_relative(root);
        if (rel.begin() != rel.end()) ++counts[rel.begin()->string()];
    }
    for (const auto& [group, count] : counts) spdlog::info("Loose HKX files: {} = {}", group, count);
    if (ec) spdlog::warn("Scan incomplete: {}", ec.message());
    spdlog::info("Inventory only: not binding counts; no limit changes.");
}
static void OnMessage(SKSE::MessagingInterface::Message* msg) {
    if (msg->type == SKSE::MessagingInterface::kDataLoaded) {
        try { Scan(); } catch (const std::exception& e) { spdlog::error("Scan failed: {}", e.what()); }
    }
}
SKSEPluginLoad(const SKSE::LoadInterface* skse) {
    if (!skse) return false;
    SKSE::Init(skse);
    auto dir = SKSE::log::log_directory();
    if (!dir) return false;
    *dir /= "AnimationLimitExtender.log";
    auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(dir->string(), true);
    spdlog::set_default_logger(std::make_shared<spdlog::logger>("ALE", sink));
    spdlog::flush_on(spdlog::level::info);
    spdlog::info("AnimationLimitExtender 0.1.1 - diagnostics only");
    const auto version = skse->RuntimeVersion();
    spdlog::info("Runtime: {}.{}.{}.{}", version[0], version[1], version[2], version[3]);
    if (version[0] != 1 || (version[1] != 6 && version[1] != 7)) {
        spdlog::error("Unsupported runtime family"); return false;
    }
    const auto* messaging = SKSE::GetMessagingInterface();
    return messaging && messaging->RegisterListener(OnMessage);
}
