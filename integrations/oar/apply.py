#!/usr/bin/env python3
"""Apply the experimental ALE source integration to an OAR checkout."""
from pathlib import Path
import sys
root=Path(sys.argv[1])
target=root/"src/ReplacerMods.cpp"
header=root/"src/ALESourceBridge.h"
if header.exists(): raise SystemExit("ALESourceBridge.h already exists")
source=target.read_text(encoding="utf-8")
edits=[["#include \"ReplacerMods.h\"","#include \"ReplacerMods.h\"\n#include \"ALESourceBridge.h\""],["\t\tauto& animFile = search->second;","\t\tauto& animFile = search->second;\n\t\tauto addWithContext = [&](const auto& file, bool variant) {\n\t\t\tconst ale_source::Context context{a_originalIndex, a_animPath, animFile.fullPath, variant};\n\t\t\tconst ale_source::Scope scope(context);\n\t\t\treturn a_replacerProjectData->TryAddAnimationToAnimationBundleNames(file.fullPath, file.hash);\n\t\t};"],["a_replacerProjectData->TryAddAnimationToAnimationBundleNames(variantToAdd.fullPath, variantToAdd.hash)","addWithContext(variantToAdd, true)"],["a_replacerProjectData->TryAddAnimationToAnimationBundleNames(animFile.fullPath, animFile.hash)","addWithContext(animFile, false)"],["\t\t\tnewReplacementAnimation = std::make_unique<ReplacementAnimation>(variants, a_originalIndex, animFile.fullPath, a_stringData->name.data(), _conditionSet.get());","\t\t\tif (!variants.empty()) {\n\t\t\t\tnewReplacementAnimation = std::make_unique<ReplacementAnimation>(variants, a_originalIndex, animFile.fullPath, a_stringData->name.data(), _conditionSet.get());\n\t\t\t}"],["\tconst auto newIndex = static_cast<uint16_t>(stringData->animationNames.size());\n\tif (newIndex >= Settings::uAnimationLimit) {","\tconst auto count = stringData->animationNames.size();\n\tif (count >= Settings::uAnimationLimit || count >= 65534) {\n\t\tif (ale_source::record(stringData, static_cast<uint32_t>(count), Settings::uAnimationLimit, a_path)) {\n\t\t\treturn static_cast<uint16_t>(-1); // no native replacement for this candidate yet\n\t\t}"],["\t// Add the animation to the list\n\tstringData->animationNames.push_back(a_path.data());","\tconst auto newIndex = static_cast<uint16_t>(count);\n\t// Add the animation to the list\n\tstringData->animationNames.push_back(a_path.data());"]]
for old,new in edits:
    if source.count(old)!=1:
        raise SystemExit("OAR source anchor mismatch: "+old[:100])
    source=source.replace(old,new,1)
header.write_text(Path(__file__).with_name("ALESourceBridge.h").read_text(encoding="utf-8"),encoding="utf-8")
target.write_text(source,encoding="utf-8")
print("Applied ALE source bridge; build and test OAR separately.")
