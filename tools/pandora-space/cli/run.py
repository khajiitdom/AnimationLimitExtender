"""ALE Pandora 5000 command line only. Keep this launcher outside MO2/plugins."""
import json
from pathlib import Path
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from ALE_Pandora_5000 import Directory, GOAL, analyze, build_zip, require, save_report


def main():
    import argparse
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--data",type=Path,required=True,help="Merged Skyrim Data directory visible from MO2")
    ap.add_argument("--out",type=Path,required=True,help="Existing directory outside game and mods")
    ap.add_argument("--build",action="store_true",help="Create a test ZIP if at least 5000 verified pairs exist")
    args=ap.parse_args()
    require(args.out.is_dir() and args.data.is_dir(),"Invalid --data or --out")
    out=Path(tempfile.mkdtemp(prefix="ALE-5000-",dir=args.out))
    view=Directory(args.data)
    result=analyze(view)
    save_report(out,result[2])
    print(json.dumps(result[2],indent=2))
    print("Output:",out)
    if args.build and len(result[1])>=GOAL:
        build_zip(out,view,result)
        print("Verified three-file ZIP. Playback needs in-game testing.")
    else:
        print("Report only. No patch generated.")


if __name__=="__main__":
    main()
