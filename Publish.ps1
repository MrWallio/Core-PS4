# Makes the files the app downloads: updates/latest.txt and the packages. Works in Windows PowerShell 5.1 and PowerShell 7.
#   ./Publish.ps1 -NewKey                                          Once, before the first build
#   ./Publish.ps1 -Package C:\out\Core-PS4.pkg -Update C:\out\Core-PS4-update.pkg -Version 1.02       New app
#   ./Publish.ps1 -Pack 3                                          New game patch, from updates/settings.txt
# Then commit and push. GitHub adds a new app to Releases, with the text from docs/releases. Anyone with the key file can send updates to every console, so never share or commit it.
param([switch] $NewKey, [string] $Package, [string] $Update, [string] $Version, [int] $Pack = -1,
      [string] $KeyFile = (Join-Path $HOME 'Core-PS4-signing-key/key.xml'))
$ErrorActionPreference = 'Stop'
$utf8 = New-Object Text.UTF8Encoding $false
function Hex([byte[]] $Bytes) { -join ($Bytes | ForEach-Object { $_.ToString('x2') }) }

if ($NewKey) {
    if (Test-Path -LiteralPath $KeyFile) { throw "$KeyFile already exists. Consoles only accept updates signed with it." }
    $rsa = New-Object Security.Cryptography.RSACryptoServiceProvider 2048
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $KeyFile) | Out-Null
    [IO.File]::WriteAllText($KeyFile, $rsa.ToXmlString($true), $utf8)
    $public = Hex $rsa.ExportParameters($false).Modulus
    $header = "#pragma once`n// The public half of the update signing key, written by Publish.ps1 -NewKey. Safe to share.`n#ifndef UPDATE_KEY`n#define UPDATE_KEY \`n    `"$public`"`n#endif`n"
    [IO.File]::WriteAllText((Join-Path $PSScriptRoot 'src/update_key.h'), $header, $utf8)
    "Key saved to $KeyFile. Back it up somewhere private."
    return
}

$folder = Join-Path $PSScriptRoot 'updates'
$latest = Join-Path $folder 'latest.txt'
$settings = Join-Path $folder 'settings.txt'
New-Item -ItemType Directory -Force -Path $folder | Out-Null
$values = @{ pack = '0' }
if (Test-Path -LiteralPath $latest) {
    foreach ($line in [IO.File]::ReadAllLines($latest)) {
        if ($line.StartsWith('> ')) { break }
        $name, $value = $line -split '=', 2
        $values[$name] = $value
    }
}
if ($Package) {
    if ($Version -notmatch '^\d{1,2}\.\d\d$') { throw 'Give -Version in the form 1.02' }
    $shown = $Version -replace '^0', ''
    $Version = $shown.PadLeft(5, '0')
    # 02.01 was the last release before the numbering restarted at 1.00
    if ($values.app -and $values.app -ne '02.01' -and $Version -lt $values.app) { throw "Version $($values.app) is already published." }
    if (-not (Test-Path -LiteralPath (Join-Path $PSScriptRoot "docs/releases/v$shown.md"))) { throw "Write docs/releases/v$shown.md first. It becomes the text on the Releases page." }
    $bytes = [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $Package).Path)
    [IO.File]::WriteAllBytes((Join-Path $folder "Core-PS4-v$shown.pkg"), $bytes)
    if ($Update) { Copy-Item -LiteralPath $Update -Destination (Join-Path $folder "Core-PS4-v$shown-update.pkg") -Force }
    $values.app = $Version
    $values.size = $bytes.Length
    $values.sha256 = Hex ([Security.Cryptography.SHA256]::Create().ComputeHash($bytes))
}
if (-not $values.app) { throw 'Publish a package first.' }
if ($Pack -ge 0) {
    if ($Pack -le [int] $values.pack) { throw "Game patch $($values.pack) is already published. Use a higher number." }
    $values.pack = $Pack
}
$body = "app=$($values.app)`nsize=$($values.size)`nsha256=$($values.sha256)`npack=$($values.pack)`n"
if (Test-Path -LiteralPath $settings) { $body += [IO.File]::ReadAllText($settings).Replace("`r`n", "`n").TrimEnd() + "`n" }
$rsa = New-Object Security.Cryptography.RSACryptoServiceProvider
$rsa.FromXmlString([IO.File]::ReadAllText($KeyFile))
$signature = Hex $rsa.SignData($utf8.GetBytes($body), 'SHA256')
[IO.File]::WriteAllText($latest, "signature=$signature`n$body", $utf8)
# Git must not change line endings, or the signature stops matching.
[IO.File]::WriteAllText((Join-Path $folder '.gitattributes'), "* -text`n", $utf8)
"Ready: app v$($values.app -replace '^0', ''), game patch $($values.pack). Commit the updates folder to publish it."
