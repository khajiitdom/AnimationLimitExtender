#pragma once
#include "AdditionalIds.h"
#include <string>
#include <vector>
#include <optional>
#include <utility>
namespace ale {
// Own ordered pre/post registration identities, scoped to one completed
// project callback. No pointer identity, no claims about producer ownership.
// Existing IDs are not renumbered; a changed prefix is not an append.
struct RegistrationIdentityLedger {
    std::uint64_t generation=0;
    std::string project,directory;
    std::vector<std::string> before,after;
    bool appendOnly()const noexcept{
        if(!generation||project.empty()||directory.empty()||before.empty()||
            before.size()>after.size()||after.size()>65534)return false;
        for(std::size_t i=0;i<before.size();++i)
            if(before[i].empty()||before[i]!=after[i])return false;
        for(std::size_t i=before.size();i<after.size();++i)
            if(after[i].empty())return false;
        return true;
    }
    std::optional<std::size_t> appendedCount()const noexcept{
        if(!appendOnly())return {};
        return after.size()-before.size();
    }
    const std::string* resolveNative(std::uint64_t g,std::uint32_t index)const noexcept{
        if(g!=generation||!g||index>=after.size()||index>=65534)return nullptr;
        return &after[index];
    }
};
}
