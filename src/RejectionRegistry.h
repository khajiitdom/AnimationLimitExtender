#pragma once
#include "AdditionalIds.h"
#include <map>
#include <string>
#include <vector>
#include <utility>
namespace ale {
// One registration invocation, no native pointers. IDs are local to this
// scope, not interchangeable with inventory IDs or playable bindings.
class RejectionRegistry {
public:
    using Id=AdditionalIds::Id;
    explicit RejectionRegistry(Id capacity=AdditionalIds::defaultCapacity):capacity_(capacity){}
    std::optional<Id> record(const std::string& path){
        if(path.empty())return {};
        if(auto it=ids_.find(path);it!=ids_.end())return it->second;
        auto id=AdditionalIds::fromOrdinal(paths_.size(),capacity_);
        if(!id)return {};
        paths_.push_back(path);
        try { ids_.emplace(paths_.back(),*id); }
        catch(...) {paths_.pop_back();throw;}
        return id;
    }
    const std::string* resolve(Id id) const noexcept {
        auto n=AdditionalIds::ordinal(id,capacity_);
        return n&&*n<paths_.size()?&paths_[*n]:nullptr;
    }
    std::size_t size() const noexcept{return paths_.size();}
private:
    Id capacity_;
    std::map<std::string,Id> ids_;
    std::vector<std::string> paths_;
};
}
