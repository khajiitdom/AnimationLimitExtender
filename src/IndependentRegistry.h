#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <utility>
namespace ale {
// Caller serializes access; IDs are scoped to a registry generation.
// Acquired handles retain payloads across removal, never native pointers.
template<class T> class IndependentRegistry {
    std::uint64_t generation_;
    std::uint32_t limit_;
    std::map<std::uint32_t,std::shared_ptr<const T>> entries_;
public:
    IndependentRegistry(std::uint64_t generation,std::uint32_t limit):
        generation_(generation),limit_(limit) {}
    bool insert(std::uint64_t generation,std::uint32_t id,std::shared_ptr<const T> value) {
        return generation_ && generation==generation_ && id>=65536 && id<limit_ &&
            value && entries_.emplace(id,std::move(value)).second;
    }
    std::shared_ptr<const T> acquire(std::uint64_t generation,std::uint32_t id) const {
        if(!generation_||generation!=generation_)return {};
        auto it=entries_.find(id);return it==entries_.end()?nullptr:it->second;
    }
    bool erase(std::uint64_t generation,std::uint32_t id) {
        return generation_ && generation==generation_ && entries_.erase(id)==1;
    }
    void retire(){entries_.clear();generation_=0;}
    std::size_t size() const noexcept{return entries_.size();}
};
}
