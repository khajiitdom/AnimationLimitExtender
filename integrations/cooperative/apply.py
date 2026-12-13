#!/usr/bin/env python3
"""Apply reporting-only cooperative adapters to clean, pinned source checkouts.
Never changes registration limits, return values, native layout or playback.
"""
import argparse
from pathlib import Path
import subprocess

BASE = Path(__file__).resolve().parent
REVISIONS = {
    "oar": "f4e7688b065175aff70aa523073857911e15aca3",
    "injector": "83795a889f863c112b69912371a7aed99cf950f1",
}
PATCHES = {
    "oar": {
        "src/ReplacerMods.cpp": [
            ('#include "ReplacerMods.h"', '#include "ReplacerMods.h"\n#include "ALECooperativeAdapter.h"'),
            ('if (newIndex >= Settings::uAnimationLimit) {\n\t\tlogger::error("array filled to the max! not adding");',
             'if (newIndex >= Settings::uAnimationLimit) {\n\t\tale_cooperative::record(ALE_OAR_BINDING_V1, stringData->name.data(), a_path);\n\t\tlogger::error("array filled to the max! not adding");'),
        ],
    },
    "injector": {
        "src/core/NodeFactory.cpp": [
            ('#include "core/AnimationLimit.h"', '#include "core/AnimationLimit.h"\n#include "ALECooperativeAdapter.h"'),
            ('if (AnimationTableFull(names, project)) return -1;',
             'if (AnimationTableFull(names, project)) {\n            ale_cooperative::record(ALE_INJECTOR_BINDING_V1, project, a_path);\n            return -1;\n        }'),
            ('if (AnimationTableFull(names, project) || !AppendName(names, a_path)) return -1;',
             'if (AnimationTableFull(names, project)) {\n        ale_cooperative::record(ALE_INJECTOR_BINDING_V1, project, a_path);\n        return -1;\n    }\n    if (!AppendName(names, a_path)) return -1;'),
        ],
        "src/core/AnimDataRegistry.cpp": [
            ('#include "core/AnimDataRegistry.h"', '#include "core/AnimDataRegistry.h"\n#include "ALECooperativeAdapter.h"'),
            ('if (bd.size >= 0xFFFF) {\n        logger::error',
             'if (bd.size >= 0xFFFF) {\n        ale_cooperative::record(ALE_INJECTOR_MOTION_V1, a_project, clip.clipName);\n        logger::error'),
        ],
    },
}

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("producer", choices=REVISIONS)
    ap.add_argument("checkout", type=Path)
    ap.add_argument("--check", action="store_true", help="validate only, no edits")
    args = ap.parse_args()
    root = args.checkout.resolve()
    rev = subprocess.check_output(["git", "-C", str(root), "rev-parse", "HEAD"], text=True).strip()
    if rev != REVISIONS[args.producer]:
        raise SystemExit("Upstream revision mismatch; review source before rebasing the adapter")
    prepared = {}
    for relative, edits in PATCHES[args.producer].items():
        path = root / relative
        original = path.read_text(encoding="utf-8")
        changed = original
        for before, after in edits:
            if changed.count(before) != 1:
                raise SystemExit(f"Source anchor mismatch: {relative}: {before[:80]}")
            changed = changed.replace(before, after, 1)
        prepared[path] = changed
        for name, source in (
            ("ALECooperativeAdapter.h", BASE / "ALECooperativeAdapter.h"),
            ("ALECandidateAPI.h", BASE.parent.parent / "src" / "ALECandidateAPI.h"),
        ):
            dest = path.parent / name
            if dest.exists():
                raise SystemExit(f"Refusing to overwrite {dest}")
            prepared[dest] = source.read_text(encoding="utf-8")
    if not args.check:
        for path, data in prepared.items():
            path.write_text(data, encoding="utf-8")
    print(f"{args.producer}: pinned reporting adapter {'validated' if args.check else 'applied'}; native registration semantics unchanged")

if __name__ == "__main__":
    main()
