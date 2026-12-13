# ALE product scope — combined animation capacity

Supersedes the experimental private-playback-first direction of the previous decision record. v0.10.91 private numerical API was canceled by the tester and is reverted. Keep v0.10.90 as the last tester-confirmed portable baseline.

The product must transparently increase available animation capacity for existing Pandora-generated behavior, original OAR 64K and Animation Injector together. The desired additional capacity is 200,000, beyond the existing native/framework allocations, not merely 200,000 entries in an offline registry. Counts must be scoped per actual project/binding namespace; do not add separate reported counts if they share the same entries. The 32-bit sidecar is an internal option, not a new animation framework requiring authored ALE configurations.

## Current source findings
- ALE PublishProducerCatalog in src/plugin.cpp only scans unmatched loose OAR/DAR paths below the Character directory. Its snapshot is restricted to DefaultFemale / Actors\\Character. It is neither a complete producer registration ledger nor proof of overflow. The inventory is not the number of playable animations.
- OAR Hooks.cpp registers replacement paths before native LoadClips and checks the binding count after synchronized clips. Its ActiveClip and FakeClipGenerator retain native 16-bit indices. See https://github.com/ersh1/OpenAnimationReplacer/blob/f4e7688b065175aff70aa523073857911e15aca3/src/Hooks.cpp and src/ActiveClip.h at the same commit.
- Animation Injector NodeFactory.cpp checks animation name table capacity, ClipHooks.cpp preserves OAR-selected replacements, and AnimDataRegistry.cpp has a separate bound-data limit based on 16-bit ClipData indices. See https://github.com/skypia0147-dev/Animation-Injector/blob/83795a889f863c112b69912371a7aed99cf950f1/src/core/AnimDataRegistry.cpp and src/core/NodeFactory.cpp at the same commit. Node-ID extension is not animation binding extension.
- Pandora-generated graph and animation-data identities must be included. Their complete correspondence with the runtime tables has not yet been verified by ALE. No source-specific attribution from filename or count alone.

## Required product evidence
For each supported project and view, establish the original native entries, requests added by each producer, accepted and rejected identities, duplicate/alias semantics, and binding/event lifecycle. A successful implementation must retain original selection semantics, not simply provide private pose samples. The same installation must demonstrate real selected playback from all three sources beyond the existing shared limits, with correct events, root motion, transitions and paired behavior. Preserve original OAR and Injector, and verify BFCO/OStim/HipGuard compatibility separately. Progression to 100k and 200k additional playable identities depends on that integration evidence, not on portable CTest totals.

No new native adapter or extension is implemented by this revert. No source-specific attribution or capacity is claimed. Do not request another runtime solely to repeat previous diagnostics.
