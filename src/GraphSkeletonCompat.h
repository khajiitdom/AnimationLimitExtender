#pragma once
// CommonLibSSE-NG v3.7.0 forward-declares hkaSkeleton but does not define it.
// Layout reference: alandtse/CommonLibSSE-NG, include/RE/H/hkaSkeleton.h
// and hkaBone.h (also FlayaN/CommonLibVR commit 86d00ed).
// Read-only borrowed engine data. Never instantiate, destroy or retain these
// native objects. A later dependency providing the real header takes priority.
#if __has_include(<RE/H/hkaSkeleton.h>)
#include <RE/H/hkaSkeleton.h>
#else
#include <RE/H/hkArray.h>
#include <RE/H/hkQsTransform.h>
#include <RE/H/hkStringPtr.h>
#include <RE/H/hkReferencedObject.h>
#include <RE/H/hkRefPtr.h>
namespace RE {
class hkLocalFrame;
struct hkaBone {
    hkStringPtr name;
    bool lockTranslation;
    std::uint8_t padding[7];
};
static_assert(sizeof(hkaBone)==0x10);
class hkaSkeleton : public hkReferencedObject {
public:
    struct LocalFrameOnBone {
        hkRefPtr<hkLocalFrame> frame;
        std::int16_t boneIndex;
        std::uint8_t padding[6];
    };
    ~hkaSkeleton() override;
    hkStringPtr name;
    hkArray<std::int16_t> parentIndices;
    hkArray<hkaBone> bones;
    hkArray<hkQsTransform> referencePose;
    hkArray<float> referenceFloats;
    hkArray<hkStringPtr> floatSlots;
    hkArray<LocalFrameOnBone> localFrames;
};
static_assert(sizeof(hkaSkeleton)==0x78);
}
#endif
