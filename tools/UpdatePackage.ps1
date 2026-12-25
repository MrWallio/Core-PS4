# Builds a package that installs over the app, as a game update does. Build.ps1 runs it, in Windows PowerShell 5.1.
# PkgTool can only label a package as a full app or as a small patch without the data the PS4 needs. So this builds a full
# one and changes its label before it is signed, to the one real game updates have.
param([Parameter(Mandatory)][string] $Tools, [Parameter(Mandatory)][string] $Project, [Parameter(Mandatory)][string] $Output)
$ErrorActionPreference = 'Stop'
$library = Join-Path $Tools 'LibOrbisPkg.dll'
[Reflection.Assembly]::LoadFrom($library) | Out-Null
Add-Type -ReferencedAssemblies $library -TypeDefinition @'
using System;
using System.IO;
using System.Reflection;
using LibOrbisPkg.GP4;
using LibOrbisPkg.PKG;
public static class UpdatePackage {
    public static void Build(string path, string output) {
        Gp4Project project;
        using (var file = File.OpenRead(path)) project = Gp4Project.ReadFrom(file);
        var builder = new PkgBuilder(PkgProperties.FromGp4(project, Path.GetDirectoryName(path)));
        var field = typeof(PkgBuilder).GetField("pkg", BindingFlags.NonPublic | BindingFlags.Public | BindingFlags.Instance);
        builder.Write(output, line => {
            var package = (Pkg)field.GetValue(builder);
            if (package != null) package.Header.content_flags = ContentFlags.GD_AC | ContentFlags.Unk_x8000000 | ContentFlags.SUBSEQUENT_PATCH;
        });
        var header = new byte[0x7C];
        using (var file = File.OpenRead(output)) file.Read(header, 0, header.Length);
        if (header[0x77] != 0x1A || header[0x78] != 0x4A) throw new Exception("The package was not labelled as an update.");
    }
}
'@
[UpdatePackage]::Build($Project, $Output)
