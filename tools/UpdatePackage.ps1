# Builds a package that installs over the app, as a game update does. Runs in Windows PowerShell 5.1.
# An update belongs to one full package: it holds that package's digests and PlayGo file, and has no licence of its own.
# Only the start of the file depends on that, so this makes one update, for the oldest package in the -Base folder, and a
# start piece for every package there, named after its content digest. The app puts the right one on the update.
# PkgTool cannot make one, so this builds a full package and changes those parts before it is signed.
param([Parameter(Mandatory)][string] $Tools, [Parameter(Mandatory)][string] $Project,
      [Parameter(Mandatory)][string] $Base, [Parameter(Mandatory)][string] $Output)
$ErrorActionPreference = 'Stop'
$library = Join-Path $Tools 'LibOrbisPkg.dll'
[Reflection.Assembly]::LoadFrom($library) | Out-Null
Add-Type -ReferencedAssemblies $library, 'System.Core' -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using LibOrbisPkg.GP4;
using LibOrbisPkg.PKG;

// The general digests of an update: slot 10 is the full package's content digest, slot 12 its game digest.
public class UpdateDigests : GeneralDigestsEntry {
    public byte[] BaseContent, BaseGame;
    public override uint Length { get { return 0x1C0; } }
    public override void Write(Stream s) {
        var data = new byte[0x1C0];
        data[0] = 0xD2; data[1] = 0x56; data[2] = 1; data[3] = 1;
        int set = (int)set_digests | 1 << 10 | 1 << 12;
        for (int i = 0; i < 4; ++i) data[28 + i] = (byte)(set >> (24 - 8 * i));
        for (int slot = 1; slot < 8; ++slot) Digests[(GeneralDigest)(1 << slot)].CopyTo(data, slot * 32);
        BaseContent.CopyTo(data, 10 * 32);
        BaseGame.CopyTo(data, 12 * 32);
        s.Write(data, 0, data.Length);
    }
}

public static class UpdatePackage {
    static uint Read(byte[] d, int at) { return (uint)(d[at] << 24 | d[at + 1] << 16 | d[at + 2] << 8 | d[at + 3]); }
    static byte[] Part(byte[] d, int at, int size) { var part = new byte[size]; Array.Copy(d, at, part, 0, size); return part; }
    static byte[] Entry(byte[] d, uint id) {
        for (int i = 0; i < Read(d, 0x10); ++i) {
            int at = (int)Read(d, 0x18) + i * 32;
            if (Read(d, at) == id) return Part(d, (int)Read(d, at + 16), (int)Read(d, at + 20));
        }
        throw new Exception("The full package has no entry " + id.ToString("x"));
    }

    static void Change(Pkg pkg, byte[] full, string version) {
        var digests = Entry(full, 0x80);
        pkg.GeneralDigests = new UpdateDigests { BaseContent = Part(digests, 32, 32), BaseGame = Part(digests, 64, 32) };
        var changes = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<changeinfo>\n  <changes app_ver=\"" + version +
            "\">\n    <![CDATA[\n      See github.com/MrWallio/Core-PS4\n    ]]>\n  </changes>\n</changeinfo>\n";
        pkg.Entries.RemoveAll(e => e.Id == EntryId.LICENSE_DAT || e.Id == EntryId.LICENSE_INFO);
        pkg.Entries[pkg.Entries.FindIndex(e => e.Id == EntryId.GENERAL_DIGESTS)] = pkg.GeneralDigests;
        pkg.Entries.Add(new GenericEntry((EntryId)0x1008, "app/playgo-chunk.dat") { FileData = Entry(full, 0x1001) });
        pkg.Entries.Add(new GenericEntry((EntryId)0x1260, "changeinfo/changeinfo.xml") { FileData = Encoding.UTF8.GetBytes(changes) });

        // Lay the entries out again, as PkgBuilder does
        pkg.Digests.FileData = new byte[pkg.Entries.Count * 32];
        pkg.EntryNames = new NameTableEntry();
        pkg.Entries[pkg.Entries.FindIndex(e => e.Id == EntryId.ENTRY_NAMES)] = pkg.EntryNames;
        foreach (var entry in pkg.Entries.OrderBy(e => e.Name, StringComparer.Ordinal)) pkg.EntryNames.GetOffset(entry.Name);
        var old = pkg.Metas.Metas.ToDictionary(m => m.id);
        pkg.Metas.Metas.Clear();
        uint at = (uint)pkg.Header.body_offset;
        foreach (var entry in pkg.Entries) {
            MetaEntry before;
            old.TryGetValue(entry.Id, out before);
            var meta = new MetaEntry { id = entry.Id, NameTableOffset = pkg.EntryNames.GetOffset(entry.Name), DataOffset = at,
                DataSize = entry == (Entry)pkg.Metas ? (uint)pkg.Entries.Count * 32 : entry.Length,
                Flags1 = before == null ? 0 : before.Flags1, Flags2 = before == null ? 0 : before.Flags2 };
            pkg.Metas.Metas.Add(meta);
            entry.meta = meta;
            at = (at + meta.DataSize + 15) & ~15u;
        }
        pkg.Metas.Metas.Sort((a, b) => a.id.CompareTo(b.id));
        if (at > pkg.Header.body_offset + pkg.Header.body_size) throw new Exception("The entries do not fit.");
        pkg.Header.flags = PKGFlags.Unknown | PKGFlags.INTERNAL;
        pkg.Header.content_flags = ContentFlags.GD_AC | ContentFlags.CUMULATIVE_PATCH | ContentFlags.FIRST_PATCH | ContentFlags.PATCHGO;
        pkg.Header.entry_count = (uint)pkg.Entries.Count;
        pkg.Header.entry_count_2 = (ushort)pkg.Entries.Count;
        pkg.Header.entry_table_offset = pkg.Metas.meta.DataOffset;
        pkg.Header.main_ent_data_size = (uint)new Entry[] { pkg.EntryKeys, pkg.ImageKey, pkg.GeneralDigests, pkg.Metas, pkg.Digests }.Sum(e => e.Length);
    }

    const int StartSize = 0x4000;  // The same as start_size in src/updates_online.h

    public static void BuildAll(string path, string bases, string output) {
        var fulls = Directory.GetFiles(bases, "Core-PS4-v*.pkg").OrderBy(f => f, StringComparer.Ordinal).ToArray();
        if (fulls.Length == 0) throw new Exception("No Core-PS4-v*.pkg in " + bases);
        if (Directory.Exists(output)) foreach (var old in Directory.GetFiles(output, "*.start")) File.Delete(old);
        Directory.CreateDirectory(output);
        string main = Path.Combine(output, "Core-PS4-update.pkg"), other = Path.Combine(output, "other.tmp");
        byte[] first = null;
        foreach (var full in fulls) {
            var target = first == null ? main : other;
            Build(path, full, target);
            var built = File.ReadAllBytes(target);
            if (first == null) first = built;
            if (built.Length != first.Length || !built.Skip(StartSize).SequenceEqual(first.Skip(StartSize)))
                throw new Exception("The update for " + full + " differs after its start.");
            var digest = Part(Entry(File.ReadAllBytes(full), 0x80), 32, 32);
            File.WriteAllBytes(Path.Combine(output, BitConverter.ToString(digest).Replace("-", "").ToLowerInvariant() + ".start"), Part(built, 0, StartSize));
        }
        File.Delete(other);
    }

    static void Build(string path, string fullPath, string output) {
        var full = File.ReadAllBytes(fullPath);
        if (Read(full, 0) != 0x7F434E54 || Read(full, 0x78) != 0x0A000000) throw new Exception(fullPath + " is not a full package.");
        Gp4Project project;
        using (var file = File.OpenRead(path)) project = Gp4Project.ReadFrom(file);
        var builder = new PkgBuilder(PkgProperties.FromGp4(project, Path.GetDirectoryName(path)));
        var field = typeof(PkgBuilder).GetField("pkg", BindingFlags.NonPublic | BindingFlags.Public | BindingFlags.Instance);
        bool changed = false;
        // The first message after the package is laid out, and before its entries are written
        builder.Write(output, line => {
            var pkg = (Pkg)field.GetValue(builder);
            if (changed || pkg == null || !line.Contains("Writing data")) return;
            Change(pkg, full, pkg.ParamSfo.ParamSfo["APP_VER"].ToString());
            changed = true;
        });
        if (!changed) throw new Exception("The package was not made into an update.");
    }
}
'@
[UpdatePackage]::BuildAll($Project, $Base, $Output)
