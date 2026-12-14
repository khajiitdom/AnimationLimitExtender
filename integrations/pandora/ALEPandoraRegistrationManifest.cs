// SPDX-License-Identifier: GPL-3.0-or-later
// Experimental ALE producer cooperation. This manifest preserves ordered
// generated identities; it does not change HKX or native binding indices.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text.Json;
using Pandora.API.Patch.Skyrim64;

namespace Pandora.Skyrim.Format.Nemesis;

internal static class ALEPandoraRegistrationManifest
{
    private sealed record ProjectEntry(
        string Project, string CharacterFile, string BehaviorFile, string SkeletonFile,
        string CharacterSha256, uint InitialNameCount, string[] AnimationNames);

    private sealed record Manifest(
        int SchemaVersion, string Producer, string UpstreamRevision,
        string Scope, ProjectEntry[] Projects);

    internal static int Write(IProjectManager manager)
    {
        string root = manager.GetOutputDirectory().FullName;
        var projects = new List<ProjectEntry>();
        var identifiers = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (var project in manager.GetAllProjects().OrderBy(p => p.Identifier, StringComparer.Ordinal))
        {
            if (!project.Valid)
                continue;
            var character = project.CharacterPackFile;
            if (character is null || !manager.ActivePackFiles.Contains(character) || !character.ExportSuccess)
                continue;

            string file = character.OutputHandle.FullName;
            string relative = Path.GetRelativePath(root, file);
            if (Path.IsPathRooted(relative) || relative == ".." ||
                relative.StartsWith(".." + Path.DirectorySeparatorChar, StringComparison.Ordinal) ||
                relative.StartsWith(".." + Path.AltDirectorySeparatorChar, StringComparison.Ordinal))
                throw new InvalidDataException("Character export is outside the configured output folder");
            if (!identifiers.Add(project.Identifier))
                throw new InvalidDataException("Duplicate project identifier");
            var names = character.AnimationNames.ToArray();
            if (names.Any(string.IsNullOrEmpty))
                throw new InvalidDataException("Empty animation identity in generated list");
            string digest;
            using (var input = File.OpenRead(file))
                digest = Convert.ToHexString(SHA256.HashData(input)).ToLowerInvariant();
            projects.Add(new ProjectEntry(
                project.Identifier, relative.Replace('\\', '/'), character.BehaviorFileName,
                character.SkeletonFileName, digest, character.InitialAnimationCount, names));
        }

        // No inference of native registration success or correspondence of
        // generated list ordinals to runtime binding indices.
        var manifest = new Manifest(1, "Pandora", "1f26bbc2eb3ab5222916495af164b756bb0e5775",
            "generated-character-name-order", projects.ToArray());
        string directory = Path.Combine(root, "SKSE", "Plugins");
        Directory.CreateDirectory(directory);
        string destination = Path.Combine(directory, "ALE.PandoraRegistration.v1.json");
        string temporary = destination + "." + Guid.NewGuid().ToString("N") + ".tmp";
        try
        {
            using (var output = new FileStream(temporary, FileMode.CreateNew, FileAccess.Write, FileShare.None))
                JsonSerializer.Serialize(output, manifest);
            File.Move(temporary, destination, overwrite: true);
        }
        finally
        {
            if (File.Exists(temporary))
                File.Delete(temporary);
        }
        return projects.Count;
    }
}
