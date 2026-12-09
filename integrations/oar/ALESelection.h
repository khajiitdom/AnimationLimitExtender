#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>
namespace ale_source {
struct SelectionItem { bool extended; std::size_t index; std::int32_t priority; };
// Inputs include only ready extended candidates. Native wins equal priority,
// original relative ordering is stable. Evaluate each condition at most once.
template<class Evaluate>
std::optional<SelectionItem> choose(std::vector<SelectionItem> items,Evaluate&& evaluate){
    std::stable_sort(items.begin(),items.end(),[](const auto& a,const auto& b){
        if(a.priority!=b.priority)return a.priority>b.priority;
        return !a.extended&&b.extended;
    });
    for(const auto& item:items)if(evaluate(item))return item;
    return {};
}
}
