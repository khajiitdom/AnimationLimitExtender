#pragma once
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <limits>

namespace ale {
// For future exclusively owned native requests. No raw engine pointers.
// Caller serializes operations and supplies authoritative completion/cancel
// acknowledgments. A sampled loader return is not such an acknowledgment.
class PendingRequests {
public:
    using Generation = std::uint64_t;
    using Token = std::uint64_t;
    struct Request { Generation generation; std::uint16_t slot; Token token; };
    enum class Outcome { completed, cancelled, uncertain };
    explicit PendingRequests(Generation generation) : generation_(generation) {}
    PendingRequests(const PendingRequests&) = delete;
    PendingRequests& operator=(const PendingRequests&) = delete;
    std::optional<Request> begin(std::uint16_t slot) {
        if (!generation_ || retired_ || slot >= 65534 ||
            next_ == (std::numeric_limits<Token>::max)()) return {};
        const auto token = next_++;
        pending_.emplace(token, Entry{slot,false});
        return Request{generation_,slot,token};
    }
    bool acknowledge(Request request, Outcome outcome) noexcept {
        if (request.generation != generation_) return false;
        auto it = pending_.find(request.token);
        if (it == pending_.end() || it->second.slot != request.slot) return false;
        if (outcome == Outcome::uncertain) {
            it->second.uncertain = true;
            return false;
        }
        // An ambiguous request cannot be rescued by a later possibly stale
        // callback. Only authoritative generation teardown can discard it.
        if (it->second.uncertain) return false;
        pending_.erase(it);
        return true;
    }
    bool drained(std::uint16_t slot) const noexcept {
        if (!generation_ || retired_ || slot >= 65534) return false;
        for (const auto& [token, entry] : pending_)
            if (entry.slot == slot) return false;
        return true;
    }
    void retire() noexcept { retired_ = true; }
    std::size_t outstanding() const noexcept { return pending_.size(); }
private:
    struct Entry { std::uint16_t slot; bool uncertain; };
    Generation generation_;
    Token next_ = 1;
    bool retired_ = false;
    std::unordered_map<Token,Entry> pending_;
};
}
