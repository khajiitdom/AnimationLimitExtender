// SPDX-License-Identifier: GPL-3.0-or-later
// Isolated offline HKX experiment inspired by Community Behaviors' description
// of LoadClips' unrostered path. Uses Pandora's pinned HKX2E dependency and
// public serialization API. No Community Behaviors SDK or runtime code copied.
using HKX2E;
using System.Security.Cryptography;
using System.Text.Json;

internal static class Program
{
    private sealed record ProjectEntry(string Project, string CharacterFile,
        string BehaviorFile, string SkeletonFile, string CharacterSha256,
        uint InitialNameCount, string[] AnimationNames);
    private sealed record Manifest(int SchemaVersion, string Producer,
        string UpstreamRevision, string Scope, ProjectEntry[] Projects);

    private const string Revision = "1f26bbc2eb3ab5222916495af164b756bb0e5775";
    private const int MaximumNames = 1_100_000;

    private static int Main(string[] args)
    {
        try
        {
            if (args.Length == 2 && args[0] == "list")
            {
                var manifest = ReadManifest(args[1]);
                foreach (var project in manifest.Projects)
                {
                    var names = project.AnimationNames;
                    bool eligible = names.Length > project.InitialNameCount &&
                        names.Length > 0 && UniqueTail(names);
                    Console.WriteLine($"{project.Project}: {names.Length} names; " +
                        (eligible ? $"candidate last added name: {names[^1]}" : "no eligible final name"));
                }
                return 0;
            }
            if (args.Length == 4 && args[0] == "inspect")
            {
                var project = ReadManifest(args[1]).Projects.SingleOrDefault(
                    p => string.Equals(p.Project, args[2], StringComparison.Ordinal))
                    ?? throw new InvalidDataException("Exact project identifier not found");
                var root = GeneratedRoot(args[1]);
                RequireLastName(project, args[3]);
                var audit = GraphAudit.Scan(root.FullName, args[3], project.AnimationNames.Length - 1);
                Console.WriteLine(JsonSerializer.Serialize(audit, new JsonSerializerOptions { WriteIndented = true }));
                return audit.EligibleForOfflineCandidate ? 0 : 3;
            }
            if (args.Length != 6 || args[0] != "create" || args[5] != "--ordinary-clip-only")
            {
                Console.Error.WriteLine("list <Pandora manifest>");
                Console.Error.WriteLine("inspect <Pandora manifest> <project> <exact last added name>");
                Console.Error.WriteLine("create <Pandora manifest> <project> <exact last added name> <new empty output directory> --ordinary-clip-only");
                Console.Error.WriteLine("For an isolated experiment only. Do not use synchronized, paired, locomotion or root-motion-dependent clips. No graph validation or in-game guarantee.");
                return 2;
            }
            Create(args[1], args[2], args[3], args[4]);
            return 0;
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine($"Pilot refused or failed: {ex.Message}");
            return 1;
        }
    }

    private static Manifest ReadManifest(string path)
    {
        var file = new FileInfo(path);
        if (!file.Exists || file.Length > 256L * 1024 * 1024)
            throw new InvalidDataException("Missing or oversized manifest");
        using var input = file.OpenRead();
        var result = JsonSerializer.Deserialize<Manifest>(input)
            ?? throw new InvalidDataException("Invalid manifest");
        if (result.SchemaVersion != 1 || result.Producer != "Pandora" ||
            result.UpstreamRevision != Revision || result.Scope != "generated-character-name-order" ||
            result.Projects is null)
            throw new InvalidDataException("Unsupported manifest provenance");
        var identifiers = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (var project in result.Projects)
        {
            if (project is null || string.IsNullOrWhiteSpace(project.Project) ||
                !identifiers.Add(project.Project) || project.AnimationNames is null ||
                project.AnimationNames.Length > MaximumNames ||
                project.InitialNameCount > project.AnimationNames.Length ||
                project.AnimationNames.Any(string.IsNullOrWhiteSpace))
                throw new InvalidDataException("Invalid or duplicate project/name list");
        }
        return result;
    }

    private static string Tail(string name) => name.Replace('\\', '/').Split('/')[^1];
    private static bool UniqueTail(string[] names)
    {
        var tail = Tail(names[^1]);
        return tail.EndsWith(".hkx", StringComparison.OrdinalIgnoreCase) &&
            names.Count(n => string.Equals(Tail(n), tail, StringComparison.OrdinalIgnoreCase)) == 1;
    }

    private static (hkRootLevelContainer Root, IList<string> Names) ReadCharacter(Stream stream)
    {
        var reader = new BinaryReaderEx(stream);
        var deserializer = new MetaPackFileDeserializer();
        var root = deserializer.Deserialize(reader, true) as hkRootLevelContainer
            ?? throw new InvalidDataException("Not a character pack file");
        if (root.namedVariants.FirstOrDefault()?.variant is not hkbCharacterData data ||
            data.stringData?.animationNames is not IList<string> names)
            throw new InvalidDataException("No character animation-name array");
        return (root, names);
    }

    private static bool Under(string parent, string child)
    {
        string relative = Path.GetRelativePath(parent, child);
        return relative == "." || (!Path.IsPathRooted(relative) &&
            relative != ".." && !relative.StartsWith(".." + Path.DirectorySeparatorChar, StringComparison.Ordinal) &&
            !relative.StartsWith(".." + Path.AltDirectorySeparatorChar, StringComparison.Ordinal));
    }

    private static void RejectReparseAncestors(string path)
    {
        for (DirectoryInfo? dir = new DirectoryInfo(path); dir is not null; dir = dir.Parent)
            if (dir.Exists && dir.Attributes.HasFlag(FileAttributes.ReparsePoint))
                throw new InvalidDataException("Reparse-point directory not allowed for this isolated pilot");
    }

    private static string Digest(Stream stream) => Convert.ToHexString(SHA256.HashData(stream)).ToLowerInvariant();

    private static DirectoryInfo GeneratedRoot(string manifestPath)
    {
        var manifestFile = new FileInfo(manifestPath);
        var plugins = manifestFile.Directory ?? throw new InvalidDataException("Invalid manifest path");
        var skse = plugins.Parent ?? throw new InvalidDataException("Invalid manifest path");
        var root = skse.Parent ?? throw new InvalidDataException("Invalid manifest path");
        if (!plugins.Name.Equals("Plugins", StringComparison.OrdinalIgnoreCase) ||
            !skse.Name.Equals("SKSE", StringComparison.OrdinalIgnoreCase))
            throw new InvalidDataException("Expected manifest under generated SKSE/Plugins");
        return root;
    }

    private static void RequireLastName(ProjectEntry project, string expected)
    {
        var original = project.AnimationNames;
        if (original.Length <= project.InitialNameCount || !UniqueTail(original) ||
            !string.Equals(original[^1], expected, StringComparison.Ordinal))
            throw new InvalidDataException("Only the exact unique final added animation may be omitted");
    }

    private static void Create(string manifestPath, string projectName, string expected, string output)
    {
        var manifestFile = new FileInfo(manifestPath);
        var root = GeneratedRoot(manifestPath);
        var project = ReadManifest(manifestFile.FullName).Projects.SingleOrDefault(
            p => string.Equals(p.Project, projectName, StringComparison.Ordinal))
            ?? throw new InvalidDataException("Exact project identifier not found");
        var original = project.AnimationNames;
        RequireLastName(project, expected);
        if (string.IsNullOrWhiteSpace(project.CharacterFile) || Path.IsPathRooted(project.CharacterFile))
            throw new InvalidDataException("Character path must be relative");
        var source = Path.GetFullPath(Path.Combine(root.FullName, project.CharacterFile));
        var destinationRoot = Path.GetFullPath(output);
        if (!Under(root.FullName, source) || !source.EndsWith(".hkx", StringComparison.OrdinalIgnoreCase) ||
            Under(root.FullName, destinationRoot) || Under(destinationRoot, root.FullName) ||
            Directory.Exists(destinationRoot) || File.Exists(destinationRoot))
            throw new InvalidDataException("Use a new isolated directory outside the generated output");
        RejectReparseAncestors(Path.GetDirectoryName(source)!);
        RejectReparseAncestors(destinationRoot);
        if (new FileInfo(source).Attributes.HasFlag(FileAttributes.ReparsePoint))
            throw new InvalidDataException("Character file reparse point not allowed");

        string sourceHash;
        hkRootLevelContainer character;
        IList<string> names;
        using (var input = new FileStream(source, FileMode.Open, FileAccess.Read, FileShare.Read))
        {
            sourceHash = Digest(input);
            if (!sourceHash.Equals(project.CharacterSha256, StringComparison.OrdinalIgnoreCase))
                throw new InvalidDataException("Character file does not match manifest SHA256");
            input.Position = 0;
            (character, names) = ReadCharacter(input);
        }
        if (!names.SequenceEqual(original, StringComparer.Ordinal))
            throw new InvalidDataException("Serialized name order differs from generated manifest");
        var graphAudit = GraphAudit.Scan(root.FullName, expected, original.Length - 1);
        if (!graphAudit.EligibleForOfflineCandidate)
            throw new InvalidDataException("Graph review did not identify a unique ordinary clip; run inspect for details");
        names.RemoveAt(names.Count - 1);

        // Deliberately not a MO2-ready tree. A later isolated runtime test
        // requires review of the actual behavior and clip metadata first.
        Directory.CreateDirectory(destinationRoot);
        var candidate = Path.Combine(destinationRoot, "candidate.character.hkx");
        try
        {
            using (var file = new FileStream(candidate, FileMode.CreateNew, FileAccess.Write, FileShare.None))
            {
                var writer = new BinaryWriterEx(file);
                new PackFileSerializer().Serialize(character, writer, HKXHeader.SkyrimSE());
            }
            string candidateHash;
            using (var file = File.OpenRead(candidate))
            {
                candidateHash = Digest(file);
                file.Position = 0;
                var (_, readBack) = ReadCharacter(file);
                if (!readBack.SequenceEqual(original.Take(original.Length - 1), StringComparer.Ordinal))
                    throw new InvalidDataException("Round-trip name-order verification failed");
            }
            var report = new
            {
                status = "offline candidate only; no runtime evidence",
                project = project.Project,
                characterFile = project.CharacterFile,
                omittedName = expected,
                sourceSha256 = sourceHash,
                candidateSha256 = candidateHash,
                originalCount = original.Length,
                candidateCount = original.Length - 1,
                runtimePlaybackVerified = false,
                otherSerializedFieldsVerified = false,
                graphAudit
            };
            using (var file = new FileStream(Path.Combine(destinationRoot, "pilot-report.json"), FileMode.CreateNew))
                JsonSerializer.Serialize(file, report, new JsonSerializerOptions { WriteIndented = true });
            Console.WriteLine($"Created isolated candidate: {candidate}");
            Console.WriteLine("Original generated file unchanged. NOT a playable-capacity result. Do not install before review.");
        }
        catch
        {
            if (File.Exists(candidate)) File.Delete(candidate);
            throw;
        }
    }
}
