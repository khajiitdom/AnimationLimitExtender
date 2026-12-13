#pragma once
// Experimental source-level cooperation with ALE. This does not override
// native registration failures or use returned tokens as native indices.
#include "ALECandidateAPI.h"
#include <Windows.h>
#include <string_view>
#include <cstdint>
namespace ale_cooperative {
inline void record(std::uint32_t kind,const char* project,std::string_view name) noexcept {
    if(!project||name.empty()||name.size()>4096)return;
    const std::string_view p(project);
    if(p.empty()||p.size()>4096)return;
    const auto module=::GetModuleHandleW(L"AnimationLimitExtender.dll");
    if(!module)return;
    const auto fn=reinterpret_cast<ALERecordCandidateFnV1>(::GetProcAddress(module,"ALE_RecordCandidateV1"));
    if(fn)(void)fn(kind,p.data(),static_cast<std::uint32_t>(p.size()),name.data(),
        static_cast<std::uint32_t>(name.size()));
}
}
