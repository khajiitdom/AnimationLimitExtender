#pragma once
#include "RejectionRegistry.h"
#include <tuple>
#include <set>
namespace ale {
// Copies source metadata, never a SubMod or condition pointer. Different
// original clips or variant groups may share an asset and logical ID.
struct ReplacementIdentity {
    std::uint16_t originalIndex=0;
    std::string originalPath, groupPath, assetPath;
    bool variant=false;
    auto key() const {return std::tie(originalIndex,originalPath,groupPath,assetPath,variant);}
    bool operator<(const ReplacementIdentity& rhs) const {return key()<rhs.key();}
};
using ReplacementIdentities=std::set<ReplacementIdentity>;
}
