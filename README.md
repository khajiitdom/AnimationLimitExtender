# Animation Limit Extender

Experimental diagnostics only; no native limit changes. v0.1.1 uses static vcpkg libraries with dynamic MSVC runtime and accepts Skyrim 1.6.x and 1.7.x in its diagnostic load guard. 1.7.104 and other runtimes are untested; CommonLibSSE-NG v3.7.0 compatibility is not established. Native engine hooks require separate runtime validation. Loose HKX counts are not actual binding counts; BSA excluded. Install DLL in Data/SKSE/Plugins and inspect AnimationLimitExtender.log in the SKSE log directory. Next step: native binding inspection and serialized index analysis.
