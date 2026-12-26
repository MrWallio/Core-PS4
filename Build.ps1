# Builds the Core-PS4 packages: the full app, and an update that installs over it. Works in Windows PowerShell 5.1 and PowerShell 7.
#   ./Build.ps1 -Toolchain C:\OpenOrbis\PS4Toolchain -LlvmBin C:\LLVM\bin -Libjbc C:\ps4-libjbc -Output C:\out
param(
    [Parameter(Mandatory)][string] $Toolchain,
    [Parameter(Mandatory)][string] $LlvmBin,
    [Parameter(Mandatory)][string] $Libjbc,
    [Parameter(Mandatory)][string] $Output,
    [string] $Base  # A folder with every released full package, such as full. Without it, only the full package is built
)
$ErrorActionPreference = 'Stop'
$version = '01.05'  # Shown as v1.04. Keep app_version in src/screen.h the same
$baseVersion = '01.02'  # The same in every package, so an update matches the app it is installed over
$id = 'CORE00001'
$contentId = "IV0000-${id}_00-COREPS4COMP00001"
$Toolchain = (Resolve-Path -LiteralPath $Toolchain).Path
$LlvmBin = (Resolve-Path -LiteralPath $LlvmBin).Path
$Libjbc = (Resolve-Path -LiteralPath $Libjbc).Path
if ($Base) { $Base = (Resolve-Path -LiteralPath $Base).Path }
$sample = Join-Path $Toolchain 'samples/system'
$common = Join-Path $Toolchain 'samples/_common'
$tools = Join-Path $Toolchain 'bin/windows'

function Step($Program, [string[]] $Arguments) {
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Program failed with exit code $LASTEXITCODE" }
}

$stage = Join-Path $Output $id
$objects = Join-Path $Output 'objects'
foreach ($folder in @($objects) + @('sce_module', 'sce_sys/about', 'assets/fonts', 'assets/misc' | ForEach-Object { Join-Path $stage $_ })) {
    New-Item -ItemType Directory -Force -Path $folder | Out-Null
}
$shipped = @('sce_module/libc.prx', 'sce_module/libSceFios2.prx', 'sce_sys/about/right.sprx', 'assets/fonts/Gontserrat-Regular.ttf')
foreach ($file in $shipped) { Copy-Item -LiteralPath (Join-Path $sample $file) -Destination (Join-Path $stage $file) -Force }
$ours = @()  # create-gp4 only packages a fixed set of asset folders, so these all go in "misc".
foreach ($file in 'stock/DefaultEngine.ini', 'stock/DefaultInput.ini', 'stock/PS4Engine.ini', 'patched/ChatWidget.uasset', 'patched/ChatWidget.uexp', 'patched/Athena_PlayerController.uasset', 'patched/Athena_PlayerController.uexp', 'logo.rgba') {
    $packaged = 'assets/misc/' + (Split-Path -Leaf $file)
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot "assets/$file") -Destination (Join-Path $stage $packaged) -Force
    $ours += $packaged
}
$ours += 'assets/misc/coreps4.prx'  # Built below
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'assets/icon0.png') -Destination (Join-Path $stage 'sce_sys/icon0.png') -Force

$env:OO_PS4_TOOLCHAIN = $Toolchain
$target = @('--target=x86_64-pc-freebsd12-elf', '-fPIC', '-funwind-tables', '-O2')
$cpp = $target + @('-std=gnu++17', "-isystem$Toolchain/include/c++/v1", "-isystem$Toolchain/include", "-isystem$common", "-I$Libjbc", '-DGRAPHICS_USES_FONT')
Step "$LlvmBin/clang++.exe" ($cpp + @('-Wall', '-Wextra', '-Werror', '-c', "$PSScriptRoot/src/main.cpp", '-o', "$objects/main.o"))
Step "$LlvmBin/clang++.exe" ($cpp + @('-w', '-c', "$common/graphics.cpp", '-o', "$objects/graphics.o"))
foreach ($name in 'jailbreak', 'kernelrw') {
    # Third-party C code that edits live kernel data, so it is built without optimisation, as its authors do.
    Step "$LlvmBin/clang.exe" @('--target=x86_64-pc-freebsd12-elf', '-fPIC', '-funwind-tables', '-O0', '-w', "-isystem$Toolchain/include", '-c', "$Libjbc/$name.c", '-o', "$objects/$name.o")
}
Step "$LlvmBin/ld.lld.exe" @('-m', 'elf_x86_64', '-pie', '--script', "$Toolchain/link.x", '--eh-frame-hdr', '-o', "$objects/app.elf",
    "-L$Toolchain/lib", '-lc', '-lkernel', '-lc++', '-lSceVideoOut', '-lSceSysmodule', '-lSceFreeType', '-lSceUserService', '-lScePad',
    '-lSceImeDialog', '-lSceCommonDialog',
    "$Toolchain/lib/crt1.o", "$objects/main.o", "$objects/graphics.o", "$objects/jailbreak.o", "$objects/kernelrw.o")

# The plugin that GoldHEN loads into Fortnite. It uses nothing but the PS4's own kernel library.
Step "$LlvmBin/clang++.exe" ($target + @('-std=gnu++17', "-isystem$Toolchain/include/c++/v1", "-isystem$Toolchain/include", '-fvisibility=hidden', '-fno-exceptions', '-fno-rtti',
    '-Wall', '-Wextra', '-Werror', '-c', "$PSScriptRoot/plugin/coreps4.cpp", '-o', "$objects/plugin.o"))
Step "$LlvmBin/ld.lld.exe" @('-m', 'elf_x86_64', '-pie', '--script', "$Toolchain/link.x", '-e', '_init', '--eh-frame-hdr', '-o', "$objects/plugin.elf",
    "-L$Toolchain/lib", '-lkernel', "$objects/plugin.o")

Push-Location -LiteralPath $stage
try {
    Step "$tools/create-fself.exe" @("-in=$objects/plugin.elf", "-out=$objects/plugin.oelf", '--lib=assets/misc/coreps4.prx', '--paid', '0x3800000000000011')
    Step "$tools/create-fself.exe" @('-in', "$objects/app.elf", '--out', "$objects/app.oelf", '--eboot', 'eboot.bin', '--paid', '0x3800000000000011')
    $sfo = 'sce_sys/param.sfo'
    Step "$tools/PkgTool.Core.exe" @('sfo_new', $sfo)
    foreach ($entry in @(
        @('APP_TYPE', 'Integer', '4', '1'), @('APP_VER', 'Utf8', '8', $version), @('ATTRIBUTE', 'Integer', '4', '2'),  # 2: X confirms on the PS4's own keyboard. With 0, Circle does
        @('CATEGORY', 'Utf8', '4', 'gd'), @('FORMAT', 'Utf8', '4', 'obs'), @('CONTENT_ID', 'Utf8', '48', $contentId), @('DOWNLOAD_DATA_SIZE', 'Integer', '4', '0'),
        @('SYSTEM_VER', 'Integer', '4', '0'), @('TITLE', 'Utf8', '128', 'Core-PS4'), @('TITLE_ID', 'Utf8', '12', $id),
        @('VERSION', 'Utf8', '8', $baseVersion))) {
        Step "$tools/PkgTool.Core.exe" @('sfo_setentry', $sfo, $entry[0], '--type', $entry[1], '--maxsize', $entry[2], '--value', $entry[3])
    }
    $files = (@('eboot.bin', $sfo, 'sce_sys/icon0.png') + $shipped + $ours) -join ' '
    Step "$tools/create-gp4.exe" @('-out', 'app.gp4', "--content-id=$contentId", '--files', $files)
    Step "$tools/PkgTool.Core.exe" @('pkg_build', 'app.gp4', $Output)
    $built = @("$Output/$contentId.pkg")
    if ($Base) {
        $built += "$Output/update/Core-PS4-update.pkg"
        Step "$tools/PkgTool.Core.exe" @('sfo_setentry', $sfo, 'CATEGORY', '--type', 'Utf8', '--maxsize', '4', '--value', 'gp')
        Step 'powershell.exe' @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "$PSScriptRoot/tools/UpdatePackage.ps1", '-Tools', $tools, '-Project', "$stage/app.gp4", '-Base', $Base, '-Output', "$Output/update")
    }
    foreach ($package in $built) {
        $checks = & "$tools/PkgTool.Core.exe" pkg_validate $package
        if ($LASTEXITCODE -ne 0 -or -not $checks -or ($checks | Where-Object { $_ -notmatch '^\[OK\]' })) { throw "$package is damaged: $checks" }
    }
} finally { Pop-Location }
Get-ChildItem -LiteralPath $Output -Filter '*.pkg' | Select-Object Name, Length
