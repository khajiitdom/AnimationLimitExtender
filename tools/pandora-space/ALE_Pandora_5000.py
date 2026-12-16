"""Opt-in MO2 tool / CLI. Only reads installed files. Produces a report and optionally a ZIP."""
import collections
import hashlib
import io
import json
import re
import struct
import tempfile
import zipfile
from pathlib import Path

GOAL = 5000
ROOT = "meshes/actors/character/"
MALE = ROOT+"Characters/DefaultMale.hkx"
FEMALE = ROOT+"Characters Female/DefaultFemale.hkx"
MASTER = ROOT+"Behaviors/0_Master.hkx"
CORE = (MALE, FEMALE, MASTER)
MAGIC = bytes.fromhex("57e0e05710c0c010")
PREFIX = "animations/opensex/../"
FOLDERS = {"llanub", "llbillyy", "llbaka", "llfunnybiz", "llleito"}
SHA = lambda data: hashlib.sha256(data).hexdigest()


def require(ok, message):
    if not ok:
        raise ValueError(message)


def key(s):
    return s.lower().replace("\\", "/")


def safe(parts):
    return all(p and p not in {".", ".."} and p.isascii() and
               not re.search(r'[<>:"/\\|?*\x00-\x1f]', p) and p[-1] not in " ."
               and not re.match(r"(?i)^(con|prn|aux|nul|com[1-9]|lpt[1-9])(\.|$)", p)
               for p in parts)


def read(path, limit=192*1024**2):
    require(path and path.is_file(), "Missing loose file: "+str(path))
    require(0 < path.stat().st_size <= limit, "Unexpected file size: "+str(path))
    return path.read_bytes()


def u32(b, pos):
    return struct.unpack_from("<I", b, pos)[0]


def ascii_string(data, start, end):
    stop = data.find(b"\0", start, min(start+1024, end))
    require(0 <= start <= stop < end, "Bad HKX string")
    return data[start:stop].decode("latin1")


class Pack:
    """Narrow reader for Pandora SE packfile v8. No unpacking or native object execution."""
    def __init__(self, data):
        self.data = data
        require(data[:8] == MAGIC and u32(data, 12) == 8 and data[16:20] == b'\x08\x01\x00\x01'
                and u32(data, 20) == 3 and u32(data, 24) == 2 and data[40:55].startswith(b'hk_2010.2.0')
                and data[160:168] == b'__data__', "Unsupported HKX. Need Skyrim SE Pandora 64-bit packfile v8")
        fields = struct.unpack_from('<7I', data, 180)
        base, local, glob, virt, exp, imp, end = fields
        self.base, self.local, self.glob = base, local, glob
        self.fields = fields
        names = u32(data, 84)
        require(208 <= names < base and 0 < local <= glob <= virt <= exp <= imp <= end
                and base+end == len(data) and (glob-local)%8 == 0, "Unexpected HKX sections")
        self.fix = {}
        for src, dst in struct.iter_unpack('<ii', memoryview(data)[base+local:base+glob]):
            if src == -1:
                continue
            require(0 <= src <= local-8 and 0 <= dst < local and src not in self.fix, "Bad local fixup")
            self.fix[src] = dst
        self.objects = collections.defaultdict(list)
        cache = {}
        for off in range(base+virt, base+exp-11, 12):
            obj, section, index = struct.unpack_from('<iii', data, off)
            if obj == -1:
                continue
            require(section == 0 and 0 <= obj < local and 0 <= index < base-names, "Bad class fixup")
            if index not in cache:
                cache[index] = ascii_string(data, names+index, base)
            self.objects[cache[index]].append(obj)

    def name(self, src):
        require(src in self.fix, "No fixup for requested HKX string")
        return ascii_string(self.data, self.base+self.fix[src], self.base+self.local)

    def roster(self):
        (obj,) = self.objects["hkbCharacterStringData"]
        self.array = self.fix[obj+0x30]
        self.size_at = self.base+obj+0x38
        size, cap = struct.unpack_from('<II', self.data, self.size_at)
        require(0 < size <= 150000 and cap == 0x80000000 | size and
                self.array+8*size <= self.local, "Unsupported animationNames storage")
        self.names = [self.name(self.array+8*i) for i in range(size)]
        return self.names

    def clips(self):
        for obj in self.objects["hkbClipGenerator"]:
            require(obj+0x72 <= self.local, "Clip exceeds data section")
            name = key(self.name(obj+0x48)) if obj+0x48 in self.fix else ""
            index = struct.unpack_from("<H", self.data, self.base+obj+0x70)[0]
            yield obj, name, index

    def compact(self, moves):
        # Replace early aliases by direct names. Remove only later duplicate entries.
        # Adjust the local-fixup table, never move the object or string data itself.
        old = self.names
        dropped = set(moves.values())
        require(len(moves) == len(dropped) == GOAL and not dropped.intersection(moves),
                "Alias plan is not one-to-one")
        order = [moves.get(i,i) for i in range(len(old)) if i not in dropped]
        require(len(set(order)) == len(order), "Duplicate relocation target")
        start = self.base+self.local
        result = bytearray(self.data[:start])
        old_end = self.array+8*len(old)
        for src, dst in struct.iter_unpack('<ii', memoryview(self.data)[start:self.base+self.glob]):
            if self.array <= src < old_end:
                i, rem = divmod(src-self.array, 8)
                require(not rem, "Unaligned array fixup")
                if i >= len(order):
                    continue
                dst = self.fix[self.array+8*order[i]]
            result.extend(struct.pack('<ii',src,dst))
        delta = self.base+self.glob-len(result)
        require(delta == 8*GOAL and delta%16 == 0, "Fixup table length mismatch")
        result.extend(self.data[self.base+self.glob:])
        struct.pack_into("<II",result,self.size_at,len(order),0x80000000 | len(order))
        for i in range(2,7):
            struct.pack_into("<I",result,180+i*4,self.fields[i]-delta)
        verify = Pack(result)
        require(verify.roster() == [old[i] for i in order] and verify.objects == self.objects,
                "Roster failed readback")
        require(result[verify.base+verify.glob:] == self.data[self.base+self.glob:],
                "Global or virtual fixups changed")
        return result


class Directory:
    def __init__(self, data):
        self.data = Path(data)

    def resolve(self, rel):
        p = self.data.joinpath(*rel.split("/"))
        return p if p.is_file() else None

    def files(self, rel):
        return [p for p in (self.data/rel).rglob("*") if p.is_file() and p.suffix.lower()==".hkx"]


class MOFiles:
    def __init__(self, org):
        self.org = org

    def resolve(self, rel):
        p = self.org.resolvePath(rel)
        return Path(p) if p and Path(p).is_file() else None

    def files(self, rel):
        paths,stack,seen = [],[rel],set()
        while stack:
            folder=stack.pop()
            if key(folder) in seen:
                continue
            seen.add(key(folder))
            require(len(seen)<250000, "Folder nesting limit")
            for item in self.org.findFiles(folder, lambda n: str(n).lower().endswith(".hkx")):
                p=Path(item)
                if not p.is_absolute():
                    p=self.resolve(folder+"/"+p.name)
                require(p and p.is_file(), "Cannot inspect behavior or replacer from archive: "+str(item))
                paths.append(p)
            for child in self.org.listDirectories(folder):
                require(child not in {"", ".", ".."} and "/" not in child and chr(92) not in child,
                        "Unexpected MO2 folder name")
                stack.append(folder+"/"+child)
        return paths


def match_bytes(a,b):
    if not a or not b or a.suffix.lower()!=".hkx" or b.suffix.lower()!=".hkx":
        return "missing_or_archived", None
    try:
        if a.stat().st_size != b.stat().st_size:
            return "different_size", None
        left = read(a, 64*1024**2)
        if left != read(b, 64*1024**2):
            return "different_content", None
        if len(left)<208 or left[:8]!=MAGIC or left[16:18]!=b'\x08\x01' or b"hkaAnimationBinding\0" not in left:
            return "unsupported_asset", None
        return "identical", SHA(left)
    except (OSError,ValueError):
        return "unreadable", None


def analyze(view, progress=lambda *args: None):
    core = {}
    hashes = {}
    for rel in CORE:
        path = view.resolve(rel)
        require(path, "Missing "+rel+". Enable the Pandora output and disable older ALE patches.")
        buf = read(path)
        core[rel] = Pack(buf)
        hashes[rel] = SHA(buf)
    male, female, master = [core[p] for p in CORE]
    mn,fn = male.roster(),female.roster()
    require(len(mn)==len(fn), "Character rosters differ in length")
    mkeys,fkeys = [key(p) for p in mn],[key(p) for p in fn]
    groups = collections.defaultdict(list)
    for i,p in enumerate(fkeys):
        groups[p.split("/")[-1]].append(i)
    master_clips = list(master.clips())
    refs = collections.defaultdict(list)
    for obj,p,i in master_clips:
        refs[p].append(obj)
    require(len(master_clips)>GOAL, "Unexpected or incomplete 0_Master")
    # Keep serialized indices in other behavior files within the stable prefix.
    maximum = max((i for _,_,i in master_clips if i!=65535), default=-1)
    other, conflict = set(),set()
    behaviors = view.files(ROOT+"Behaviors")
    require(any(p.name.lower()=="0_master.hkx" for p in behaviors), "Master missing from behavior scan")
    for path in behaviors:
        if path.name.lower()=="0_master.hkx":
            continue
        pack = Pack(read(path))
        for _,name,i in pack.clips():
            other.add(name)
            if i!=65535:
                maximum=max(i,maximum)
    for folder in ("OpenAnimationReplacer","DynamicAnimationReplacer"):
        for path in view.files(ROOT+"animations/"+folder):
            conflict.add(path.name.lower())
            for part in path.parts:
                if part.lower().startswith("_variants_"):
                    conflict.add(part[10:].lower()+".hkx")
    # Reject strings targeted by another fixup, including distinct node fields.
    fix_count = collections.Counter(master.fix.values())
    eligible = []
    for base,indices in groups.items():
        if len(indices)!=2 or base in conflict or not base.endswith(".hkx"):
            continue
        i,j=indices
        src,dst=fkeys[i],fkeys[j]
        x,y=src.split("/"),dst.split("/")
        if not (src.startswith(PREFIX) and len(x)==5 and x[3] in FOLDERS and
                len(y)==3 and y[0]=="animations" and safe(x[3:]+y) and
                len(src)>=len(dst) and j>maximum and i<j and
                src==mkeys[i] and dst==mkeys[j] and mn[j]==fn[j] and
                len(refs.get(src,[]))==1 and dst not in refs and src not in other):
            continue
        obj=refs[src][0]
        ptr = master.fix[obj+0x48]
        if fix_count[ptr]!=1 or any(ptr+n in fix_count for n in range(1,len(src)+1)):
            continue
        eligible.append((i,j,obj))
    require(len(behaviors)>1,"No additional behavior files found")
    stats=collections.Counter()
    verified=[]
    for step,(i,j,obj) in enumerate(eligible):
        if step%100==0:
            progress(step,len(eligible))
        a,b=fkeys[i].replace(PREFIX,"animations/",1),fkeys[j]
        verdict,digest=match_bytes(view.resolve(ROOT+a),view.resolve(ROOT+b))
        stats[verdict]+=1
        if digest:
            verified.append((i,j,obj,digest))
    progress(len(eligible),len(eligible))
    report={"mode":"experimental physical roster compaction", "required":GOAL,
            "roster_per_project":len(fn),"eligible":len(eligible),"results":dict(stats),
            "verified_pairs":len(verified),"planned_per_project":GOAL if len(verified)>=GOAL else 0,
            "master_clips":len(master_clips),"scanned_behaviors":len(behaviors),
            "highest_serialized_clip_index":maximum,"input_sha256":hashes,
            "game_playback_verified":False,"native_limit_change":0}
    return core,verified,report


def produce(view, core, verified, report, progress=lambda *args:None):
    require(len(verified)>=GOAL, "Not enough exact matches, no patch")
    for path in CORE:
        require(SHA(read(view.resolve(path)))==report["input_sha256"][path],"Pandora files changed during scan")
    master=core[MASTER]
    female=core[FEMALE]
    patched=bytearray(master.data)
    plan={}
    records=[]
    redirects={}
    for step,(i,j,obj,digest) in enumerate(verified[:GOAL]):
        if step%100==0:
            progress(step,GOAL)
        src=key(female.names[i])
        dst=female.names[j]
        a,b=src.replace(PREFIX,"animations/",1),key(dst)
        require(match_bytes(view.resolve(ROOT+a),view.resolve(ROOT+b))==("identical",digest),
                "Source HKX changed during verification")
        pos=master.base+master.fix[obj+0x48]
        require(key(master.name(obj+0x48))==src and len(dst)<=len(src),"Clip mismatch")
        patched[pos:pos+len(src)] = dst.encode("ascii").ljust(len(src), b"\0")
        redirects[obj]=key(dst)
        plan[i]=j
        records.append([i,j,src,key(dst),digest])
    require(len(redirects)==GOAL and len(plan)==GOAL, "Unexpected alias count")
    new_master=Pack(patched)
    require(list(new_master.clips())==[(obj,redirects.get(obj,name),idx)
            for obj,name,idx in master.clips()], "Clip or index readback failed")
    require(new_master.objects==master.objects and new_master.fix==master.fix,"Master layout changed")
    files={MASTER:patched}
    for name in (MALE,FEMALE):
        files[name]=core[name].compact(plan)
    out=io.BytesIO()
    with zipfile.ZipFile(out,"w",compression=zipfile.ZIP_DEFLATED,compresslevel=4) as archive:
        for name,data in files.items():
            archive.writestr(name,data)
    with zipfile.ZipFile(io.BytesIO(out.getvalue())) as archive:
        require(set(archive.namelist())==set(CORE) and archive.testzip() is None,"ZIP verification failed")
    report.update({"removed_per_project":GOAL,
                   "patched_roster_per_project":len(female.names)-GOAL,
                   "output_sha256":{name:SHA(data) for name,data in files.items()},
                   "remap_source_index_direct_index_old_new_sha256":records})
    return out.getvalue()


def save_report(out, report):
    (out/"ALE-5000-report.json").write_text(json.dumps(report,indent=2),encoding="utf-8")


def build_zip(out, view, result, progress=lambda *args:None):
    data=produce(view,*result,progress=progress)
    save_report(out,result[2])
    with (out/"ALE-Pandora-5000-TEST.zip").open("xb") as stream:
        stream.write(data)


def createPlugin():
    import mobase
    from PyQt6.QtGui import QIcon
    from PyQt6.QtCore import Qt
    from PyQt6.QtWidgets import QFileDialog, QMessageBox, QProgressDialog, QApplication

    class Tool(mobase.IPluginTool):
        def init(self, organizer):
            self.org=organizer
            return True

        def name(self):
            return "ALE Pandora 5000"

        def localizedName(self):
            return self.name()

        def displayName(self):
            return self.name()

        def author(self):
            return "ALE experimental tools"

        def version(self):
            return mobase.VersionInfo(0,1,0)

        def description(self):
            return "Bandingkan file HKX aktif dan buat ZIP uji terpisah jika 5.000 pasangan identik."

        def tooltip(self):
            return self.description()

        def settings(self):
            return []

        def isActive(self):
            return True

        def icon(self):
            return QIcon()

        def display(self):
            parent=self._parentWidget()
            base=QFileDialog.getExistingDirectory(parent,"Pilih folder laporan di luar Skyrim, misalnya Desktop")
            if not base:
                return
            dlg=QProgressDialog("Membaca roster dan behavior aktif...", "Batal",0,0,parent)
            dlg.setWindowTitle(self.name())
            dlg.setWindowModality(Qt.WindowModality.ApplicationModal)
            dlg.setAutoClose(False)
            dlg.setAutoReset(False)
            dlg.setMinimumDuration(0)
            dlg.show()
            QApplication.processEvents()
            def progress(n,total):
                dlg.setRange(0,max(total,1))
                dlg.setValue(n)
                QApplication.processEvents()
                if dlg.wasCanceled():
                    raise InterruptedError("Dibatalkan")
            try:
                out=Path(tempfile.mkdtemp(prefix="ALE-5000-",dir=base))
                view=MOFiles(self.org)
                result=analyze(view,progress)
                report=result[2]
                save_report(out,report)
                dlg.hide()
                summary=("Kandidat: {eligible:,}\nIdentik: {verified_pairs:,}\nTarget: 5,000\n\nFolder: "
                         .format(**report)+str(out))
                if report["verified_pairs"]<GOAL:
                    QMessageBox.information(parent,self.name(),summary+
                        "\n\nAmbang belum terpenuhi. Hanya laporan yang dibuat. Tidak ada perubahan mod.")
                    return
                yes=QMessageBox.StandardButton.Yes
                no=QMessageBox.StandardButton.No
                choice=QMessageBox.question(parent,self.name(),summary+
                    "\n\nBuat ZIP uji 5.000 entri? Tidak dipasang otomatis. Risiko T-pose, CTD, atau "
                    "mod lain gagal memanggil jalur lama. Hanya untuk profil terpisah. Jangan simpan game.",yes|no,no)
                if choice!=yes:
                    return
                dlg.setLabelText("Verifikasi ulang dan buat ZIP uji...")
                dlg.show()
                build_zip(out,view,result,progress)
                dlg.hide()
                QMessageBox.information(parent,self.name(),summary+"\n\nZIP uji siap. Batas native tidak berubah.")
            except Exception as exc:
                dlg.hide()
                QMessageBox.warning(parent,self.name(),str(exc))
            finally:
                dlg.close()
                dlg.deleteLater()
    return Tool()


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
