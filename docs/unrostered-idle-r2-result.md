# R2 idle experiment — negative result and native backend gate

Runtime 1.6.1170, ALE v0.10.95, original OAR and Animation Injector, user's local test on 2026-12-15. No third-party assets or private logs included.

- Of 24 logged idle activations, 15 were the renamed Q7_Idle target (2 DefaultMale, 13 DefaultFemale). All 15 returned index 65535, control present, binding absent, animation absent, no OAR replacement reported. User observed T-pose. The other nine samples were unrelated original idle clips.
- R2 archive passed CRC checks. Both alias assets matched the supplied source asset byte for byte. The archive report describes two modified behavior bytes, no roster change. Asset integrity is not proof of a successful engine resource lookup.
- In the previous unmodified-idle run, DefaultFemale had 64,867 native slots (667 theoretical remaining), and OAR selected a replacement with resident animation in at least one sample. Activation-time null binding is not by itself proof of permanent failure, since loading can be deferred.
- Conclusion: merely naming an unrostered clip does not establish usable native playback on this configuration. This result does not rule out every possible native backend or prove that the asset itself can play under the alias.

## Source inspection

Pinned Animation Injector source: https://github.com/skypia0147-dev/Animation-Injector/tree/83795a889f863c112b69912371a7aed99cf950f1

- [NodeFactory.cpp](https://github.com/skypia0147-dev/Animation-Injector/blob/83795a889f863c112b69912371a7aed99cf950f1/src/core/NodeFactory.cpp#L172-L190): EnsureAnimationName returns an existing registered index or appends a name subject to the cap; it is not an independent binding provider.
- [ClipHooks.cpp](https://github.com/skypia0147-dev/Animation-Injector/blob/83795a889f863c112b69912371a7aed99cf950f1/src/core/ClipHooks.cpp#L86-L115): the late name-registration path is limited to Injector-owned, non-paired actions, and preserves OAR replacement. It does not apply to arbitrary generated Pandora clips. The source also explicitly notes that binding may be unavailable during activation.
- [AnimationPreloader.cpp](https://github.com/skypia0147-dev/Animation-Injector/blob/83795a889f863c112b69912371a7aed99cf950f1/src/core/AnimationPreloader.cpp#L117-L137): residency depends on a native index in an existing binding set and a valid native wrapper. Held Queue references and shared binding sets prohibit assuming that an apparently unused slot is free.
- [AnimationLimit.h](https://github.com/skypia0147-dev/Animation-Injector/blob/83795a889f863c112b69912371a7aed99cf950f1/src/core/AnimationLimit.h#L77-L93): name and binding capacity remain bounded by engine/OAR limits.

No public path-based binding provider for arbitrary unregistered Pandora clips was identified in the inspected source. No new runtime adapter was implemented.

## Gate for further runtime changes

Require a supported or source-controlled backend that acquires a valid native binding, establishes its file identity, preserves OAR selection and native event/motion semantics, and proves safe release including shared references, before assigning a recyclable slot. Do not treat candidate IDs, null control snapshots, a successful name append, or an apparently free slot as proof of capacity. Do not suppress the registration limit or retire existing names without an operational playback route. A future positive control must distinguish asset loadability from roster membership, and real playback from activation metadata. No further repeated R2 runtime test is requested. Disable R2 for normal play. Capacity increase verified: zero. No change to OAR, Injector, HipGuard, or normal Pandora output.
