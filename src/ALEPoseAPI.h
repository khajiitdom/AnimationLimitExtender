#pragma once
#include <stdint.h>
// ALE private numerical sampling API V1. No game pointers, native binding
// indices, engine publication or native playback authorization. All input
// and output buffers belong to the caller and must be valid/nonoverlapping
// for the duration of a call. Native C ABI on Windows x64.
enum {
    ALE_POSE_OK_V1=0, ALE_POSE_INVALID_V1=1, ALE_POSE_UNSUPPORTED_V1=2,
    ALE_POSE_BUSY_V1=3, ALE_POSE_STALE_V1=4, ALE_POSE_BUFFER_SMALL_V1=5,
    ALE_POSE_INTERNAL_V1=6
};
typedef struct ALEPoseBoneV1 {
    uint32_t index;
    float translation[3];
    float rotation[4]; // x,y,z,w
    float scale[3];
} ALEPoseBoneV1;
typedef struct ALEPoseInfoV1 {
    uint64_t handle;
    double duration;
    uint32_t logicalId;
    uint32_t boneCount;
} ALEPoseInfoV1;
#ifdef __cplusplus
extern "C" {
#define ALE_NOEXCEPT_V1 noexcept
#else
#define ALE_NOEXCEPT_V1
#endif
// sourceOrderConfirmed must be 1 only if export-rig provenance is
// independently established. The logical ID is supplied by the caller,
// not a claim of registration in ALE's runtime catalog.
// The three HKX byte buffers are copied during open; no pointer retained.
typedef uint32_t (*ALEOpenPoseFnV1)(uint32_t logicalId,
    const unsigned char* animation,uint32_t animationSize,
    const unsigned char* source,uint32_t sourceSize,
    const unsigned char* target,uint32_t targetSize,
    uint32_t sourceOrderConfirmed,ALEPoseInfoV1* info) ALE_NOEXCEPT_V1;
// Exact sample time in seconds. Output in local bone space, sparse
// target indices. No float channels, events, root motion, mirroring or blend.
// On BUFFER_SMALL, count is the required number; no bones are written.
typedef uint32_t (*ALESamplePoseFnV1)(uint64_t handle,double seconds,
    ALEPoseBoneV1* bones,uint32_t capacity,uint32_t* count) ALE_NOEXCEPT_V1;
typedef uint32_t (*ALEClosePoseFnV1)(uint64_t handle) ALE_NOEXCEPT_V1;
#ifdef __cplusplus
}
static_assert(sizeof(ALEPoseBoneV1)==44);
static_assert(sizeof(ALEPoseInfoV1)==24);
#endif
#undef ALE_NOEXCEPT_V1
