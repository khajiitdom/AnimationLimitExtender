// SPDX-License-Identifier: GPL-3.0-or-later
using HKX2E;
using System.Security.Cryptography;

internal static class GraphAudit
{
    // Enumerate actual objects reached by the public HKX2E deserializer,
    // rather than relying on optional metadata IDs or raw string searches.
    private sealed class InventoryReader : MetaPackFileDeserializer
    {
        internal IReadOnlyCollection<IHavokObject> Objects => _deserializedObjects.Values;
    }

    internal sealed record ClipMatch(string File, string FileSha256, string ClipName,
        string AnimationName, string Class, int SerializedBindingIndex, int Mode,
        bool HasTriggerArray, bool SynchronizedChild, bool ExactPath, bool UnassignedIndex);

    internal sealed record Report(string Scope, string Candidate, int RemovedOrdinal,
        int FilesRead, int BehaviorFilesRead, ClipMatch[] Matches, string[] Problems,
        bool EligibleForOfflineCandidate, bool RootMotionVerified, bool ExternalGraphsVerified,
        bool NativePlaybackVerified);

    private static string Normalize(string text) => text.Replace('\\', '/');
    private static string Tail(string text) => Normalize(text).Split('/')[^1];
    private const int FileLimit = 20000;
    private const long ByteLimit = 2L * 1024 * 1024 * 1024;
    private const long IndividualLimit = 128L * 1024 * 1024;

    internal static Report Scan(string root, string candidate, int ordinal)
    {
        string meshes = Path.Combine(root, "meshes");
        var matches = new List<ClipMatch>();
        var problems = new List<string>();
        int read = 0, graphs = 0;
        long total = 0;
        if (!Directory.Exists(meshes))
            throw new InvalidDataException("No generated meshes directory");
        // Refuse a redirected scan root. Skip no files silently: reparse
        // points discovered within the tree invalidate this audit.
        for (DirectoryInfo? d = new DirectoryInfo(meshes); d is not null; d = d.Parent)
            if (d.Attributes.HasFlag(FileAttributes.ReparsePoint))
                throw new InvalidDataException("Reparse point in scan root");
        var pending = new Stack<DirectoryInfo>();
        pending.Push(new DirectoryInfo(meshes));
        bool stop = false;
        while (pending.Count > 0 && !stop)
        {
            var directory = pending.Pop();
            foreach (var entry in directory.EnumerateFileSystemInfos())
            {
                string rel = Normalize(Path.GetRelativePath(root, entry.FullName));
                if (entry.Attributes.HasFlag(FileAttributes.ReparsePoint))
                {
                    problems.Add(rel + ": reparse point not scanned");
                    continue;
                }
                if (entry is DirectoryInfo child)
                {
                    pending.Push(child);
                    continue;
                }
                if (entry is not FileInfo file ||
                    !file.Extension.Equals(".hkx", StringComparison.OrdinalIgnoreCase))
                    continue;
                if (read >= FileLimit || file.Length > IndividualLimit ||
                    file.Length > ByteLimit - total)
                {
                    problems.Add(rel + ": scan budget exceeded; review incomplete");
                    stop = true;
                    break;
                }
                ++read;
                total += file.Length;
                try
                {
                    using var input = new FileStream(file.FullName, FileMode.Open, FileAccess.Read, FileShare.Read);
                    var reader = new InventoryReader();
                    var parsed = reader.Deserialize(new BinaryReaderEx(input), false);
                    if (parsed is not hkRootLevelContainer)
                        throw new InvalidDataException("Unexpected root object");
                    var objects = reader.Objects;
                    if (!objects.OfType<hkbBehaviorGraph>().Any())
                        continue;
                    ++graphs;
                    var syncChildren = new HashSet<hkbGenerator>(ReferenceEqualityComparer.Instance);
                    foreach (var sync in objects.OfType<BSSynchronizedClipGenerator>())
                        if (sync.pClipGenerator is not null)
                            syncChildren.Add(sync.pClipGenerator);
                    var matching = objects.OfType<hkbClipGenerator>().Where(c =>
                        !string.IsNullOrEmpty(c.animationName) &&
                        string.Equals(Tail(c.animationName), Tail(candidate), StringComparison.OrdinalIgnoreCase)).ToArray();
                    if (matching.Length == 0)
                        continue;
                    input.Position = 0;
                    string digest = Convert.ToHexString(SHA256.HashData(input)).ToLowerInvariant();
                    foreach (var clip in matching)
                        matches.Add(new ClipMatch(rel, digest, clip.name, clip.animationName,
                            clip.GetType().Name, clip.animationBindingIndex, clip.mode,
                            clip.triggers is not null, syncChildren.Contains(clip),
                            string.Equals(Normalize(clip.animationName), Normalize(candidate), StringComparison.OrdinalIgnoreCase),
                            clip.animationBindingIndex == -1));
                }
                catch (Exception ex)
                {
                    problems.Add(rel + ": " + ex.Message);
                }
            }
        }
        var result = matches.OrderBy(m => m.File, StringComparer.Ordinal).ThenBy(m => m.ClipName, StringComparer.Ordinal).ToArray();
        // Deliberately narrow first experiment: no guessing via basename,
        // no synchronized child, explicit trigger array, subclass or
        // preassigned binding index. This does NOT prove ordinary gameplay
        // semantics or absence of root-motion metadata outside this scan.
        bool eligible = problems.Count == 0 && graphs > 0 && result.Length == 1 &&
            result[0].Class == nameof(hkbClipGenerator) && result[0].ExactPath &&
            !result[0].SynchronizedChild && !result[0].HasTriggerArray &&
            result[0].UnassignedIndex && result[0].Mode is 0 or 1;
        return new Report("reachable serialized objects in generated meshes HKX files only",
            candidate, ordinal, read, graphs, result, problems.ToArray(), eligible,
            false, false, false);
    }
}
