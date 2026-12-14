# Dynamic slot virtualization — owner-approved experiment

Branch created from cooperative prototype 6841ddf. Main stays v0.10.93. Cooperative native branch stays at v0.10.94. The owner explicitly approved trying dynamic slot virtualization after the native extension attempt reached a blocker. Target remains +200,000 to +1,000,000 playable assets (not a count of metadata), normal Pandora/OAR/Injector workflows and native playback. Recycling is now allowed on this branch only if native ownership and release can be proved.

## Current implementation and real blocker

Existing BindingPool is synchronous and engine-independent. It accepts only explicitly reserved slots; its abstract backend must establish binding readiness and safe retirement. Its legacy VirtualRegistry ID ceiling is not the same as AdditionalIds' one-million additional namespace. Do not equate either with engine capacity or extend the simulator as a substitute for the backend.

The pinned OAR [LoadClips integration](https://github.com/ersh1/OpenAnimationReplacer/blob/f4e7688b065175aff70aa523073857911e15aca3/src/Hooks.cpp) registers paths before native binding creation. Its [ReplacerMods.cpp](https://github.com/ersh1/OpenAnimationReplacer/blob/f4e7688b065175aff70aa523073857911e15aca3/src/ReplacerMods.cpp) associates replacements and preload requests with the native slot. Injector's [AnimationPreloader](https://github.com/skypia0147-dev/Animation-Injector/blob/83795a889f863c112b69912371a7aed99cf950f1/src/core/AnimationPreloader.cpp) holds shared binding-set preload references, including across graph changes, and only recycles loader objects after their own state clears. This does NOT establish that a native binding slot can be safely repurposed.

Do not assume a graph change, absence of a clip control, or a successful unload of one loader means there are no other native references. Do not claim slot ownership based on unused numeric headroom. Do not overwrite a live OAR/Injector registration or treat a logical token as a native index.

## New external source evidence

[Community Behaviors](https://github.com/Cassieandstuff/Community-Behaviors/tree/a633c888a4c682d6b83d613058421f06cfff62b4), pinned revision a633c888a4c682d6b83d613058421f06cfff62b4, has an experimental Animation 64 implementation:
- [Animation64 debug feature descriptions](https://github.com/Cassieandstuff/Community-Behaviors/blob/a633c888a4c682d6b83d613058421f06cfff62b4/src/core/debug/DebugFlags.h) describe wider native reader, loader and writer paths, off by default. This is relevant evidence that another project is actively developing native extension, not evidence of 200K playback.
- [AnimationLoad interface commentary](https://github.com/Cassieandstuff/Community-Behaviors/blob/a633c888a4c682d6b83d613058421f06cfff62b4/src/platform/game/AnimationLoad.h) describes native streaming keyed by resource identity, binding installation, and a distinct unrostered clip path with its own control. These are upstream research assertions; the exact lifecycle and applicability to ALE still need confirmation. No copied native implementation, offsets, or unverified interface calls.
- [Compatibility registry](https://github.com/Cassieandstuff/Community-Behaviors/blob/a633c888a4c682d6b83d613058421f06cfff62b4/common/config/compat/Registry.cpp) explicitly disables Animation 64 readers/loader/watch when OAR is present and lists BFCO incompatibility. Do NOT advise disabling these protections or installing CB as a drop-in solution.
- [CB-16](https://github.com/Cassieandstuff/Community-Behaviors/blob/a633c888a4c682d6b83d613058421f06cfff62b4/docs/bugs/CB-16-sync-mark-default-prefix.md) records a synchronized-clip bug with an in-game fix still unverified; [CB-17](https://github.com/Cassieandstuff/Community-Behaviors/blob/a633c888a4c682d6b83d613058421f06cfff62b4/docs/bugs/CB-17-new-native-anims-unregistered.md) records a first-launch resource-index bug. Neither establishes a capacity result.
- CB's own README describes GPL-3.0-or-later with exceptions; review licensing and provenance before incorporating any source. No code copied from CB into ALE.

## Implementation gate

Start with a controlled ordinary clip, two different already-present HKX resources in a single project, one genuinely reserved slot and a native lifecycle contract. Establish resource identity, asynchronous readiness, native control identity, exclusive ownership and safe release, then use the same slot for the second asset. Verify actual native playback plus correct identity and no stale references. Producer selection must wait for readiness or preserve original fallback; no claim of full paired/root-motion compatibility from this first experiment.

First obtain a source-backed answer to whether the native asset loader supports safe repurposing of a reserved binding, or whether its unrostered clip path can be used without consuming a slot. If a supported native lifetime interface is established, implement it against the existing pool (update its ID range and async state as needed). If it is not established, do not add simulated successes, fabricate a backend or request more user build/runtime tests. The discovered native-extension project is a separate promising research reference, not an automatic change back to native 32-bit and not a mandatory dependency.

No native backend change on branch creation. No new version or build request. Additional capacity verified: 0. No upstream issue or PR submitted.
