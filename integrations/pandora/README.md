# Pandora cooperative producer prototype

Pinned upstream: Monitor221hz/Pandora-Behaviour-Engine-Plus at 1f26bbc2eb3ab5222916495af164b756bb0e5775.

The source adapter adds a post-success export of the generated character animation-name lists in their original order. No names are removed, renumbered, truncated, or deduplicated. Project identifiers, character HKX relative paths, SHA256 of the exported character files, behavior/skeleton names and initial name counts are included. This covers only valid projects whose character pack file is active and reports successful export. It does not prove that all listed names are serialized unchanged, or that all generated graphs or motion data are valid.

The output is SKSE/Plugins/ALE.PandoraRegistration.v1.json inside the configured Pandora output directory. A successful manifest is written via a temporary file; a failed generation or manifest write may leave a previous manifest, so correlate its recorded file hashes and current output before using it. No automatic native ingestion or playback. No modification to Pandora's export success result if manifest writing fails. No new author configuration is needed.

Run `python3 integrations/pandora/apply.py /path/to/pinned-pandora --check` to check the exact anchor, or omit --check to apply in a disposable checkout. The unified workflow compiles the modified Skyrim backend with .NET 10 and uploads a separate experimental backend assembly, not a complete Pandora executable. No upstream changes or installation request.

The crucial remaining dependency is a native binding and animation-data ownership interface, with a verified mapping from these producer identities to actual native registrations. This exporter is a data producer, not a solution to the 16-bit native limit.
