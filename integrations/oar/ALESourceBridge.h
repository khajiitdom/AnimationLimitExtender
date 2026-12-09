#pragma once
// Copy this header to OAR/src with the companion source patch.
// No linkage against ALE, no engine pointers retained by the bridge.
#include <Windows.h>
#include <cstdint>
#include <string_view>
#include "ALESelection.h"
namespace ale_source {
struct Context {
    std::uint32_t originalIndex;
    std::string_view original,group;
    bool variant;
    std::uint32_t acceptedId=0;
};
inline thread_local Context* active=nullptr;
struct Scope {
    Context* old;
    explicit Scope(Context& ctx):old(active){active=&ctx;}
    ~Scope(){active=old;}
    Scope(const Scope&)=delete;
    Scope& operator=(const Scope&)=delete;
};
inline bool record(const void* strings,std::uint32_t count,std::uint32_t limit,std::string_view asset){
    auto* c=active;
    if(!c||c->original.empty()||c->group.empty()||asset.empty()||
        c->original.size()>4096||c->group.size()>4096||asset.size()>4096)return false;
    using Fn=std::uint32_t(*)(const void*,std::uint32_t,std::uint32_t,std::uint32_t,
        const char*,std::uint32_t,const char*,std::uint32_t,const char*,std::uint32_t,std::uint32_t);
    const auto module=::GetModuleHandleW(L"AnimationLimitExtender.dll");
    const auto fn=module?reinterpret_cast<Fn>(::GetProcAddress(module,"ALE_RecordOarOverflowV1")):nullptr;
    c->acceptedId=fn?fn(strings,count,limit,c->originalIndex,c->original.data(),
        static_cast<std::uint32_t>(c->original.size()),c->group.data(),
        static_cast<std::uint32_t>(c->group.size()),asset.data(),
        static_cast<std::uint32_t>(asset.size()),c->variant?1u:0u):0;
    return c->acceptedId>=65536;
}
}
