#!/usr/bin/env python3
"""Source adapter for the pinned Pandora Skyrim backend. No HKX modifications."""
import argparse
from pathlib import Path
import subprocess

REVISION = "1f26bbc2eb3ab5222916495af164b756bb0e5775"
HERE = Path(__file__).resolve().parent

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("checkout", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    root = args.checkout.resolve()
    revision = subprocess.check_output(["git", "-C", str(root), "rev-parse", "HEAD"], text=True).strip()
    if revision != REVISION:
        raise SystemExit("Pandora revision mismatch")
    source = root / "Pandora.Skyrim/Format/Nemesis/NemesisAssembler.cs"
    dest = source.with_name("ALEPandoraRegistrationManifest.cs")
    if dest.exists():
        raise SystemExit("Refusing to overwrite existing adapter")
    data = source.read_bytes()
    before = b"\t\tawait saveMetaDataTask;\n\t\tDebug.WriteLine(\"Thread\");\n\t\treturn mainTask && exportSuccess;"
    after = b"""\t\tawait saveMetaDataTask;
\t\tif (mainTask && exportSuccess)
\t\t{
\t\t\ttry
\t\t\t{
\t\t\t\tint aleProjects = ALEPandoraRegistrationManifest.Write(ProjectManager);
\t\t\t\tLogger.Info($"ALE generated identity manifest: {aleProjects} projects");
\t\t\t}
\t\t\tcatch (Exception ex)
\t\t\t{
\t\t\t\tLogger.Warn(ex, "ALE generated identity manifest could not be written; Pandora export unchanged");
\t\t\t}
\t\t}
\t\tDebug.WriteLine("Thread");
\t\treturn mainTask && exportSuccess;"""
    matches = [(a, e) for a, e in ((before, b"\n"), (before.replace(b"\n", b"\r\n"), b"\r\n")) if data.count(a) == 1]
    if len(matches) != 1:
        raise SystemExit("Pandora export completion anchor mismatch")
    anchor, ending = matches[0]
    if not args.check:
        source.write_bytes(data.replace(anchor, after.replace(b"\n", ending), 1))
        dest.write_bytes((HERE / "ALEPandoraRegistrationManifest.cs").read_bytes())
    print("Pandora generated identity source adapter validated" if args.check else "Pandora generated identity source adapter applied")

if __name__ == "__main__":
    main()
