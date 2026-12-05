# Animation Limit Extender

Experimental Skyrim SE 1.6.1170 SKSE plugin research project. Initial version is diagnostics only; it does NOT increase any native animation limit. Target: investigate 120,000+ bindings per Havok project, including Pandora-generated behavior and OAR. Global generator counts are not per-project binding counts.

Build using GitHub Actions. Install DLL under Data/SKSE/Plugins through MO2. Run the game via SKSE and inspect AnimationLimitExtender.log in Documents/My Games/Skyrim Special Edition/SKSE. The initial scanner counts loose HKX files by top-level mesh actor directory, not actual native bindings; BSA contents are excluded. No runtime hooks or patches are installed.

Next: inspect loaded hkbCharacterStringData animationNames, binding sets, clip activation and lifetime; verify OAR patches; investigate serialized index overflow before implementing any remapping. Node limit is separate. Do not use this project as a limit fix yet.
