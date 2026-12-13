# Native integration decision record — after v0.10.90

> Historical record. The private-pose-first experiment below is not the current project direction. See the [README handoff](../README.md) and [combined capacity scope](combined-capacity-scope.md) for the chosen native-extension direction and +200K to +1M target. The evidence and limitations below remain relevant.

## Decision
Retain v0.10.90 as the verified portable research baseline (tester-reported successful CI). Do not bump the plugin version for documentation alone. No native extended playback claim, new callback, invocation of an undocumented function, or modification of OAR / Animation Injector / HipGuard is authorized by the portable test results.

## Evidence
- v0.10.88: candidate range was stable across three initialization phases, but all 112 bytes differed from on-disk data. The selected PE header fields matched. Cause and actual conversion semantics remain unresolved. No conclusion about which mod caused the discrepancy.
- The OAR public Animations V1 interface exposes replacement metadata and condition-state clearing, not independent evaluated bone output, timing, or a consumer for additional logical IDs: https://github.com/ersh1/OpenAnimationReplacer/blob/f4e7688b065175aff70aa523073857911e15aca3/src/API/OpenAnimationReplacerAPI-Animations.h
- OAR's preview source shows that separate track sampling/conversion is conceptually possible, not that ALE possesses a supported native interface: https://github.com/ersh1/OpenAnimationReplacer/blob/f4e7688b065175aff70aa523073857911e15aca3/src/ActiveAnimationPreview.cpp
- Animation Injector source still limits bound data to 65535 entries because ClipData uses a 16-bit index: https://github.com/skypia0147-dev/Animation-Injector/blob/83795a889f863c112b69912371a7aed99cf950f1/src/core/AnimDataRegistry.cpp
- ALE can already create portable frames from independently compared mapping using owned copies. The native producer and native consumer are distinct outstanding dependencies. An independent export-rig mapping may avoid the need for inferred conversion in a limited proof, but is not a native playback consumer.

## First useful integration experiment
Use one normal, non-mirrored, non-additive, non-paired animation with known export rig and explicit track-to-bone mapping, plus an independently supported/cooperative playback interface. Keep the original installed OAR and Injector DLLs unchanged. Do not change game executable or require a stripped executable.

Required producer information (proposed, not an existing API): asset identity, rig identity, session/generation, exact sample timestamp, bone order, actual covered channels, whether the sample precedes post-processing, and ownership validity. Owned numeric copies only at ALE's boundary. A producer-side callback would need its own documented contract and explicit lifecycle support; ALE must not infer these guarantees from a matching address or caller flags.

Required consumer information (proposed, not an existing API): supported way to accept a prepared frame for the intended actor/clip; synchronization and invalidation rules; explicit result of acceptance/rejection; no truncation of ALE logical ID. Preserve normal engine blend, graph lifecycle and other mods' semantics. Do not infer consumer availability from a public metadata API.

## Acceptance gates
1. A real HKX with independently established source-rig mapping can produce a bone frame for the same target rig. The 242-track/116-bone case stays unsupported until its actual mapping/retargeting is known.
2. A supported consumer plays the specific ALE-selected asset with logical ID 65536, without requiring a permanently added native animation name entry. Evidence must distinguish private sampling from actual engine playback and distinguish an extended ID from an aliased legacy ID.
3. Same session's visible motion, timing, transitions and lifetime are correct; separately validate float channels, root motion and events before claiming support for them. A normal bone-only proof is not BFCO/OStim/paired/additive support.
4. No regression to normal OAR, Injector, HipGuard and Pandora behavior. Real in-game compatibility tests are required for claims of compatibility.
5. Only after these gates, prove bounded residency, registration counts, distinct selection and actual playback beyond the original index limit with 100k then 200k additional logical assets. Inventory counts and registry stress alone are not capacity evidence.

## Next dependency
Locate a supported native consumer and producer, or obtain a cooperative interface from the relevant maintainers. Do not repeat the same converter identity audit or add synthetic-only milestones to imply progress on this dependency. A proposed interface is not a shipped interface. No issue has been posted to any upstream repository by this decision record. No runtime test is requested until a meaningful integration experiment is available.
