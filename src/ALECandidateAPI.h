#pragma once
#include <stdint.h>
// Source cooperation prototype. Tokens describe rejected producer requests,
// NOT animation binding indices, native registrations, or playback permission.
enum ALECandidateKindV1 {
    ALE_OAR_BINDING_V1=1, ALE_INJECTOR_BINDING_V1=2, ALE_INJECTOR_MOTION_V1=3
};
enum ALECandidateStatusV1 {
    ALE_CANDIDATE_OK_V1=0, ALE_CANDIDATE_INVALID_V1=1,
    ALE_CANDIDATE_UNKNOWN_V1=2, ALE_CANDIDATE_SMALL_V1=3,
    ALE_CANDIDATE_ERROR_V1=4
};
typedef struct ALECandidateInfoV1 {
    uint32_t kind;
    uint32_t projectBytes; // including terminating NUL
    uint32_t nameBytes;    // including terminating NUL
} ALECandidateInfoV1;
#ifdef __cplusplus
extern "C" {
#define ALE_CANDIDATE_NOEXCEPT noexcept
#else
#define ALE_CANDIDATE_NOEXCEPT
#endif
// All nonempty caller buffers must be valid for the duration of the call.
// Strings use explicit lengths excluding NUL. Copied into ALE; no native pointers retained.
typedef uint32_t (*ALERecordCandidateFnV1)(uint32_t kind,
    const char* project,uint32_t projectBytes,const char* name,uint32_t nameBytes) ALE_CANDIDATE_NOEXCEPT;
// 0 means success; SMALL provides required sizes and writes neither string.
typedef uint32_t (*ALECopyCandidateFnV1)(uint32_t token,ALECandidateInfoV1* info,
    char* project,uint32_t projectCapacity,char* name,uint32_t nameCapacity) ALE_CANDIDATE_NOEXCEPT;
#ifdef __cplusplus
}
static_assert(sizeof(ALECandidateInfoV1)==12);
#endif
#undef ALE_CANDIDATE_NOEXCEPT
