# Animation Limit Extender

v0.1.2: experimental diagnostics only. Research target: 200,000 animations per Havok project, including Pandora-generated behavior. This number is NOT an active limit. No native patches or trampoline allocations. Dual flushed logs: SKSE log directory/AnimationLimitExtender.log and Data/SKSE/Plugins/AnimationLimitExtender.runtime.log (MO2 Overwrite or existing mod directory). Loose HKX inventory is not actual bindings; includes non-animation HKX and excludes BSA. Skyrim 1.6.1170 primary test runtime; other 1.6.x and 1.7.x untested. Next: inspect native binding sets, serialized indices, graph lifetimes, and OAR/Pandora interactions before implementing remapping.

## v0.2.0
Experimental read-only native graph diagnostics for 1.6.1170 only, queued after load/new game. Reports player graph project names, animationNames array size/capacity, and setup binding slot array size/capacity. Does not count non-null bindings or every loaded creature project. Native reads are untested in game; disable plugin if unstable. No engine limit changes. 200,000 remains a research target.

## v0.2.1
Read-only inspection of character binding variant only if its vtable matches hkbAnimationBindingSet exactly; report slot count and non-null pointer count (not active clips). Also report nested asset name entries. No native changes. Native reads remain experimental and require runtime testing.

## v0.2.2
Remove invalid nested asset reads (observed impossible counts on 1.6.1170). Report slot headroom against the 65,534 reference ceiling. MO2 artifact name is Animation Limit Extender, with generated meta.ini using the manifest version. No native limit changes.

## v0.3.0
Standalone 32-bit virtual catalogue foundation and CI tests for 200,000 IDs, preserving existing native indices and rejecting overflow. New IDs are intentionally unbound; no native slot remapping or engine integration. DLL remains the verified diagnostics path. OAR 3.2.1 source audit (ersh1/OpenAnimationReplacer commit 4d8c0f1): Hooks.cpp binding limit and synchronized index arithmetic; OpenAnimationReplacer.cpp replacement/load/unload functions and synchronized offsets use uint16_t; ActiveSynchronizedAnimation.cpp also stores uint16_t indices. These paths require coordinated changes before a real extended limit is possible. Stable MO2 package retained.

## v0.3.1
Adds an engine-independent logical slot resolver simulation. Existing slots stay fixed; 634 hypothetical slots remain at the observed 64,900 baseline. The tests cycle 135,100 additional IDs through that pool, reject exhaustion, check reference counts and stale leases after slot reassignment. Caller must serialize access and release exactly once; the lease is not an ownership token against duplicate release. Native slot allocation, actual asset registration, binding loading/unloading, OAR integration, synchronized clips and engine lifetime hooks remain unimplemented. DLL stays diagnostic only. Do not change OAR limits. MO2 package retained.

## v0.3.2
Bounded read-only instruction snapshots of seven animation functions referenced by OAR (AE Address Library IDs), at SKSE PostLoad and DataLoaded, only on 1.6.1170. Reads are limited to committed readable executable memory in the main image, 0x400 bytes per target per phase. These windows are not verified function boundaries. Both phases can already contain third-party patches; neither is guaranteed pristine. No writes, hooks, or limit changes. Existing CI tests and MO2 packaging retained. Runtime and build validation pending.

## v0.3.3
Opt-in native activation observer on Skyrim 1.6.1170 only. EnableActivationObserver=1 in Data/SKSE/Plugins/AnimationLimitExtender.ini enables a guarded vtable slot 4 chain after DataLoaded; only accepts previous native Activate or an executable entry in OAR DLL. Captures up to 48 before/after samples with bounds-checked binding metadata and calls the previous function unchanged. No animation indices or bindings are modified; no trampoline. This is a native observation hook, NOT a working remapper. OStim compatibility issue deferred; disable the observer if unstable. CI checks binary marker/version and packages SHA256/commit info; stable MO2 artifact and meta.ini retained. Build and runtime pending.

## v0.3.4
When activation hook ownership is unknown, report memory region, image owner, first 32 bytes and first direct/indirect jump destination if readable. Unknown hooks remain untouched. No remapping or new executable writes. Observer remains opt-in. Build/runtime validation pending.

## v0.3.5
Allow opt-in activation observer to chain the existing AnimationInjector.dll vfunc 4 entry on AE 1.6.1170, preserving the previously installed function and all arguments. Source audit: skypia0147-dev/Animation-Injector aac46ebc11e65840c3dac482129f66c4cad0ae0e, src/core/ClipHooks.cpp, Activate::thunk and Install. Module ownership is checked at runtime, but exact installed Injector build and downstream chain are not yet independently verified. Unknown owners still skipped. Saturating sample reservation avoids unbounded counter increments; log current top-level slot after loading a game. No native index or binding changes. Observer remains opt-in. Build/runtime pending.

## v0.3.6
Transactional binding-pool foundation with explicit reserved slots, independent lease tokens, backend bind/unbind contract and quarantine on uncertain native state. Tests exercise fake backend only; no Havok adapter exists and no native allocation or remapping is enabled. The DLL retains v0.3.5 behavior with updated version; no new game test required. Native loader integration needs verified registration, unload/queue completion and per-binding-set lifetime, plus OAR/Injector/Pandora coordination. Never infer free slots from 65534 minus array size.

## v0.3.7
Native file-manager Queue/Unload passthrough hooks (slots 1/3) based on Animation Injector aac46ebc source; only known Injector-owned executable entries accepted, no synthetic loader creation, no direct engine allocation. Up to 64 samples per operation, preserves arguments and return value. Reads only scalar fields available in OAR dummy objects, no post-Unload clip reads. Loader observer enabled in packaged INI for this test; missing key defaults off. Activation observer optional. CommonLib v3.7 lacks typed Queue/Unload ABI. Native backend still not connected to BindingPool: queue acceptance is not residency and unload return is not proof of zero references. No actual extended registration. Build/runtime unverified.

## v0.3.8
Build fix for MSVC C2664 in loader observer installation: use an opaque void* fourth argument for the synchronized generator, which is never dereferenced, preserving the four-argument Windows x64 ABI. Compile-time checks enforce both hook signatures match FileFn. Existing loader behavior and MO2 INI defaults unchanged. Build/runtime verification pending.

## v0.3.9
Adds opt-in Load slot 2 passthrough with bool return (Animation Injector source aac46ebc, PairedStartHooks.cpp and AnimationLoadObserver.cpp). Queue/Unload retain int32_t ABI. Up to 64 Load observations include bounded, vtable-checked binding-set/wrapper/binding/animation pointer snapshots before and after the call. Numeric identities only; not a lifetime guarantee, not proof of residency across threads, and no dereference after Unload. Unknown owners skipped. No native allocation, virtual remapping or extended registration; no extra trampoline. Build/runtime pending.

## v0.4.0
Adds fail-closed ReleaseEvidence contract to BindingPool: successful backend unbind alone is insufficient; require ALE reservation, same generation, exclusive access, drained pending work and native references, detached registration and absent binding. Defaults deny reuse. Fake backend tests include denial and exhaustive 128 evidence combinations. Native Unload samples now report bounded best-effort before/after snapshots for ordinary clips using the original character/index; never dereference the retired clip/context after unload. Numeric addresses may be reused and snapshots may race; transition is descriptive only, reuseAuthorized=no always. No native backend, reservation, pending-work tracker, actual remapping or limit change yet. Existing loader hook defaults and package unchanged. Build/runtime pending.

## v0.4.1
Standalone pending request ledger for explicitly owned requests, keyed by caller-assigned unique binding-set generation and monotonic token. Multiple requests on one slot block drain until individually acknowledged; stale/wrong-generation acknowledgments rejected; uncertain requests remain blocked; retired generations cannot authorize reuse. Tests are engine independent. No runtime ledger integration, native generation discovery, authoritative queue completion, native reservation or remapping yet. DLL behavior unchanged except version. Requires an owning synchronized backend to supply unique generation identities and completion evidence. No additional Skyrim test needed for this version; CI pending.

## v0.4.2
Experimental independent native registration probe for AE 1.6.1170. Requires a user-supplied known-good ordinary character animation at Data/Meshes/Actors/Character/Animations/ALE/ReservationProbe.hkx; no asset distributed. Hooks the OAR LoadClips callsite (AE ID63846+0x101), validates E8 and direct/FF25 target ownership, preserves prior chain. Before OAR, append one unique name to DefaultFemale using existing hkStringPtr capacity and native constructor ID57231 (Injector NodeFactory); no array reallocation. Guards exact project/path, size under 60000, capacity, readable unique name table, one attempt per process. Verify wrapper after prior call. OAR can still hit its limit if no headroom; do not add other animations for test. No playback, remapping, reuse, native backend or 200k limit yet. Existing loader observers disabled in packaged INI; registration probe enabled but skipped without HKX. Uses 14-byte trampoline, no longer zero. Build/runtime and installed callsite ABI/ownership not independently verified. Back up save; do not save during test. Remove test HKX and disable probe to revert.

## v0.4.3
Fix overescaped probe path; normalize slash direction, repeated separators and trailing separators in directory guard. Attempt installation on PostLoad and PostPostLoad, with DataLoaded fallback if prior OAR target unavailable; prevent duplicate installation. Log bounded callback observations and DefaultFemale guard outcomes, pre-OAR name size/capacity and unreadable/duplicate name reasons. Existing conservative size/capacity guards retained. Package test folder with README.txt; copy the same single HKX back after MO2 Replace. No actual limit increase yet. Build/runtime pending.

## v0.4.4
Validate the registered probe index against the live DefaultFemale player graph under its update lock: verify exact registered path and bounded binding wrapper identity. Log a scoped virtual ID 100000 -> native index association, no persistent native pointers. This is not a functional remapper or a native loading test. OAR/Injector asynchronous loader object/lifetime contracts are not yet sufficiently verified to synthesize Queue/Load calls safely. No engine writes beyond the existing one-name registration probe. Packaging and 14-byte trampoline unchanged. Build/runtime pending.

## v0.4.5
One-shot experimental Queue call for verified virtual ID 100000 / ALE reservation, following OAR index-only preload convention with process-lifetime full-size aligned dummy storage. Requires known Injector Queue/Unload entry owners, initially absent binding, verified live name, and activation observer. Observe residency after Queue and via native activation; no explicit Load call on dummy, no playback, no forced Unload or reuse. One retained reference until native graph/process teardown; stop watching at pre-load. This is experimental, not a verified loader ABI for arbitrary DLL versions. Test on a disposable save; walk around after loading. No limit increase. Packaging unchanged except INI and README. Build/runtime pending.

## v0.4.6
Build fix for CommonLibSSE-NG v3.7.0 missing AnimationFileManagerSingleton::GetSingleton. Use AE relocation ID 407512 from newer CommonLibSSE-NG documented accessor (SE 520994, AE 407512); read singleton pointer with ReadValue and require exact expected vtable before Queue. Runtime remains restricted to 1.6.1170. No dependency upgrade, no changes to probe strategy or packaging. Build/runtime pending.

## v0.4.7
Fix C2027 from constructing hkbContext with an incomplete hkbGeneratorOutputListener in CommonLibSSE-NG v3.7.0. Use aligned, zero-initialized process-lifetime context storage with character at offset zero, matching OAR's index-only Queue convention; assert full context size and offset. No smart-pointer destruction or fabricated class definition. This remains an experimental ABI-level Queue probe, not a constructed Havok context. Build/runtime pending.

## v0.4.8
Inspect exact wrapper/binding immediately after Queue. A resident acquisition needs no explicit Load. If Queue returned 0 and userData is 8 (pending, per OAR FakeClipGenerator::Update), permit one Load attempt through the verified Injector-owned slot 2, with existing persistent probe storage. Otherwise retain and observe; no forced Load, Unload, reuse, or playback. Queue=1/userData=4 with absent binding is inconclusive, not a successful load. Build/runtime pending.

## v0.4.9
Retry pending native Load at most once per 250 ms, for up to 90 seconds / 360 attempts, via input sink scheduling coalesced SKSE main-thread tasks. Input activity is required to schedule retries. Validate current player graph, exact path, index, set, wrapper, singleton and Injector-owned Load entry on every retry. Stop on residency, state change, timeout or pre-load-game. No repeated Queue, forced Unload, or reuse; outstanding reference remains retained until native teardown/process exit. Timeout is evaluated on the next scheduled poll, not an independent timer. No new trampoline. Build/runtime pending.

## v0.5.0
No copied ReservationProbe.hkx and no additional name-table entries. Capture pre/post OAR registration bounds, select ordinary locomotion/idle HKX in original native table (which includes Pandora registrations) or OAR/DAR replacement range; default OAR, set ProbeOriginalAnimations=1 to test original table in a separate process. Original table can include vanilla names: not proof that selected HKX was specifically added by Pandora. Use a single independent dummy request on existing shared binding; attempt one matching Unload only after resident state, same set/wrapper, verified native loader chain and acquired userData 4/12. No forced detachment, replacement or reuse of shared slots, no playback redirect. Virtual ID remains a diagnostic label. Test on disposable save and send logs. Build/runtime pending.

## v0.5.1
Supersedes the cancelled v0.5.0 build. Both OAR and original/Pandora-table probes run automatically in sequence in a single game session, with separate persistent dummy/context storage per phase. No INI edit or copied HKX. Required experimental flags default on in DLL and package. Original table can include vanilla animations. Retain uncertain requests without reuse; stop suite at save reload after it starts. Pending retries still need input activity. Development policy: each test artifact ships with all required test flags enabled and no manual INI changes; log phases separately. Build/runtime pending.
