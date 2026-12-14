# Native binding integration: remaining dependency (2026-12-15)

All five jobs at bbbb946 succeeded (GitHub Actions run 49384916020): ALE portable/Windows, OAR, Injector, Pandora Skyrim backend. This validates compilation and source adaptation, not runtime compatibility or actual additional playable animations.

## Evidence from exact sources

- [CommonLibSSE-NG v3.7.0 hkbClipGenerator](https://github.com/CharmedBaryon/CommonLibSSE-NG/blob/v3.7.0/include/RE/H/hkbClipGenerator.h): the native generator retains a 16-bit animationBindingIndex and a separate binding/control. The presence of these members does not establish how to register or own a new binding.
- [hkbAnimationBindingSet](https://github.com/CharmedBaryon/CommonLibSSE-NG/blob/v3.7.0/include/RE/H/hkbAnimationBindingSet.h) declares binding and asset-bundle arrays, but no public owning append/load interface.
- [AnimationFileManagerSingleton](https://github.com/CharmedBaryon/CommonLibSSE-NG/blob/v3.7.0/include/RE/A/AnimationFileManagerSingleton.h) exposes Load for a clip/context and leaves other methods unnamed in that revision. It does not declare a path-based extended registration method.
- [OAR FakeClipGenerator](https://github.com/ersh1/OpenAnimationReplacer/blob/f4e7688b065175aff70aa523073857911e15aca3/src/FakeClipGenerator.cpp) resolves a native binding index before creating a control; its preview update omits extracted motion, cyclic/acyclic trigger calls and echoes. It is not a complete substitute for native playback.
- [Injector AnimDataRegistry](https://github.com/skypia0147-dev/Animation-Injector/blob/83795a889f863c112b69912371a7aed99cf950f1/src/core/AnimDataRegistry.cpp) retains a distinct 16-bit bound-data index. An extended binding alone does not solve motion-data registration.
- The newer CommonLib revision used by Injector could not be retrieved in this review. Do not infer its API from v3.7.0.

## Specific maintainer questions (drafts, not submitted)

OAR/CommonLib/Havok specialists: Is there an established native API or supported ownership contract to load an animation asset and acquire a distinct binding, without consuming a legacy animation-name index? Can that binding participate in the ordinary clip lifecycle, including triggers, synchronization, unloading and graph teardown? If yes, which public source and runtime versions establish this contract? If no, is there an existing design that separates project-local binding namespaces while preserving the same behavior graph?

Animation Injector specialists: Is there an established way to associate motion/trigger metadata with an animation identity independently of the existing 16-bit bound-data index? What changes would be required in official Injector and how can an ordinary native clip retain the corresponding root-motion semantics?

Pandora specialists: Does the completed generated character-name order correspond to the serialized animation references for ordinary and synchronized clips? Where is the authoritative relationship to animation-data blocks preserved, including duplicate names?

## Decision
No new C++ version until a real binding ownership/consumption path is justified. Do not request another install/test or treat the successful producer builds as proof of capacity. Native extension remains the chosen direction; dynamic slot virtualization is not silently substituted. The next useful step is a source-backed answer to the binding ownership and consumer questions, or an explicit reconsideration of the product constraints. No upstream issue has been submitted. Verified additional playable capacity remains zero.
