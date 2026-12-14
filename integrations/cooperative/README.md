# Cooperative registration prototype
This branch is an experiment authorized by the owner. It is NOT an extension of the game limit. Main remains v0.10.93.

- `src/ALECandidateAPI.h`: versioned copied-data ABI for rejected producer requests, with separate OAR binding, Injector binding and Injector motion-data kinds.
- `src/CooperativeCandidates.h`: process-local candidate tokens; exact project label/name/kind identity, deduplication, explicit capacity bound of one million candidates across this research store. These are not per-project animation IDs or playable entries.
- `apply.py`: pinned source-only adapter for clean OAR or Injector checkout. Does not modify native registration decisions, layout, index widths or failure handling.
- Use `python3 integrations/cooperative/apply.py oar /path/to/pinned-oar --check` or `python3 integrations/cooperative/apply.py injector /path/to/pinned-injector --check` to verify anchors; omit --check to apply to a dedicated checkout. Do not apply the historical integrations/oar/apply.py to the same checkout.
- CI validates patch application and portable API; upstream DLL compilation and runtime integration are not yet validated. No upstream repositories are modified or PRs posted by this branch.

The next unresolved requirement is a supported native registration and ownership contract that can accept a distinct additional animation identity. Only after that can the cooperative producer select a real extended native binding and prove playback. Do not interpret candidate records as native success, or bypass the existing producer's rejection path. Pandora's generated identity pipeline and native consumer remain open. Final product still targets official upstream versions and original native playback.

## Build status
ALE v0.10.94 CI and patch application succeeded in run 49121871288. The unified workflow now additionally compiles each upstream DLL on Windows from its pinned checkout and validates its cooperative marker. Separate EXPERIMENTAL artifacts contain only the DLL and provenance, not full mods or an installation instruction. First upstream compilation pending CI. Keep original OAR/Injector installed. This is compilation verification for the source integration prototype, not native playback.

Run 49124361200: ALE and OAR jobs succeeded. Injector stopped before compilation at git diff --check due to newline conversion. The adapter now preserves original bytes and LF/CRLF line endings instead of text-mode rewriting. Strict diff validation retained. Injector re-run pending; no installation requested.

All four jobs passed in run 49222325496, including both upstream DLLs. The same branch now also contains the [Pandora generated identity adapter](../pandora/README.md), with backend compilation pending. These are producer interfaces only; no native owning backend yet.
