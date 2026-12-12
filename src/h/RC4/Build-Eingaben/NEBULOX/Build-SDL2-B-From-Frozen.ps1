param(
    [Parameter(Mandatory)][string]$ULaunchRelease,
    [Parameter(Mandatory)][string]$DevkitPro,
    [Parameter(Mandatory)][string]$RunName
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
if ((Get-FileHash -LiteralPath $ULaunchRelease).Hash -cne 'F17A3BBF2736611361CD957B2A94E8968D4035183DC7B0B57F6D5EE68FD5FB22') {
    throw 'Unerwartete uLaunch-Eingabe'
}

function Invoke-NativeTool([string]$Program, [string[]]$CommandArgs) {
    & $Program @CommandArgs
    if ($LASTEXITCODE -ne 0) { throw "$Program lieferte Exitcode $LASTEXITCODE." }
}

$source = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\Gepatchter-Quellbaum'))
$run = Join-Path $PSScriptRoot "build\$RunName"
if (Test-Path -LiteralPath $run) { throw "Der lokale Ausgabelauf existiert bereits: $run" }
$front = Join-Path $run 'frontend'
$backend = Join-Path $run 'backend-reference'
New-Item -ItemType Directory -Path $front, $backend | Out-Null

$libnx = Join-Path $DevkitPro 'libnx'
$portlibs = Join-Path $DevkitPro 'portlibs\switch'
$compiler = Join-Path $DevkitPro 'devkitA64\bin\aarch64-none-elf-g++.exe'
$tools = Join-Path $DevkitPro 'tools\bin'
$elf = Join-Path $front 'main.elf'
$nso = Join-Path $front 'main'
$romfs = Join-Path $source 'romfs'
$romfsImage = Join-Path $front 'romfs.bin'
$frontendSources = @(Get-ChildItem -LiteralPath (Join-Path $source 'source') -Filter '*.cpp' |
    Sort-Object Name | ForEach-Object FullName)
$frontendSources += Join-Path $PSScriptRoot 'native\home_session.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\home_music.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\home_boot.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\save_transfer.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\save_transfer_transport.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\launch_feedback.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\game_favorites.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\game_card_library.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\network_settings.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\network_shield.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\overclock_pin.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\game_removal.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\storage_center.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\expansion_stats.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\expansion_collections.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\expansion_wallpaper.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\expansion_profiles.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\expansion_backup.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\expansion_digest.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\expansion_health.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\expansion_health_report.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\expansion_rescue.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\homebrew_usb.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\shared_cheats.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\mod_package.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\mod_manager.cpp'
$frontendSources += Join-Path $PSScriptRoot 'localization\localization.cpp'
$frontendSources += Join-Path $PSScriptRoot 'localization\fallback_font.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\mod_catalog.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\utility_cheat_export.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\mission_config.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\mission_status.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\performance_clock.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\system_memory.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\tv_size.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\battery_charge.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\performance_fan.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\support_download.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\support_install_plan.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\support_install_files.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\support_install_worker.cpp'
$frontendSources += Join-Path $PSScriptRoot 'native\home_update.cpp'
$architecture = '-march=armv8-a+crc+crypto', '-mtune=cortex-a57', '-mtp=soft', '-fPIE'
$includes = "-isystem$libnx/include", "-isystem$portlibs/include", "-isystem$portlibs/include/SDL2",
    "-I$PSScriptRoot/native", "-I$PSScriptRoot/localization", "-I$PSScriptRoot/native/utility", "-I$source/source"
$flags = '-D__SWITCH__', '-D_REENTRANT', '-DCURL_STATICLIB', '-std=gnu++20', '-Wall', '-Wextra', '-Werror',
    '-O2', '-g', '-ffunction-sections', '-fdata-sections', '-fno-exceptions', '-fno-rtti',
    "-specs=$libnx/switch.specs", "-L$libnx/lib", "-L$portlibs/lib"
$libs = '-lSDL2_image', '-lSDL2_ttf', '-lSDL2', '-lharfbuzz', '-lfreetype',
    '-lpng', '-lturbojpeg', '-ljpeg', '-lwebp', '-lbz2', '-lz', '-lEGL',
    '-lglapi', '-ldrm_nouveau', '-ljson-c', '-lcurl', '-lminizip', '-larchive', '-llzma', '-llz4', '-lzstd', '-lexpat',
    '-lmbedtls', '-lmbedx509', '-lmbedcrypto', '-lnx', '-lpthread'

$oldDevkitPro = $env:DEVKITPRO
$bootTrace = @('smInitialize', 'appletInitialize', 'hidInitialize', 'timeInitialize', 'fsInitialize',
    'fsdevMountSdmc', 'setsysInitialize', 'setsysGetFirmwareVersion') | ForEach-Object { "-Wl,--wrap=$_" }
try {
    $env:DEVKITPRO = $DevkitPro.Replace('\', '/')
    Invoke-NativeTool $compiler @('--version')
    Invoke-NativeTool $compiler ($architecture + $includes + $flags + $frontendSources + $bootTrace +
        @('-Wl,--start-group') + $libs + @('-Wl,--end-group', "-Wl,-Map,$front/main.map", '-o', $elf))
    Invoke-NativeTool (Join-Path $tools 'elf2nso.exe') @($elf, $nso)
    Invoke-NativeTool (Join-Path $tools 'build_romfs.exe') @($romfs, $romfsImage)
} finally {
    $env:DEVKITPRO = $oldDevkitPro
}

# Keep the upstream qlaunch executable outside an Atmosphère directory.
$release = [IO.Compression.ZipFile]::OpenRead((Resolve-Path -LiteralPath $ULaunchRelease).Path)
try {
    $npdm = $release.GetEntry('ulaunch/bin/uMenu/main.npdm')
    [IO.Compression.ZipFileExtensions]::ExtractToFile($npdm, (Join-Path $front 'main.npdm'))
    $menuMetaPath = Join-Path $front 'main.npdm'
    if ((Get-FileHash -LiteralPath $menuMetaPath).Hash -cne 'DF9A1EA34AF08DE5E485EA31B3A8C216699C82FC7AFF3859FBD998E8C2A42B50') {
        throw 'Unerwartete uLaunch-ECS-Metadaten'
    }
    # Grant only svcGetSystemInfo (0x6f) in the two matching capability lists of our HOME applet.
    # This leaves qlaunch/uSystem and all title/loader verification unchanged.
    $menuMeta = [IO.File]::ReadAllBytes($menuMetaPath)
    foreach ($offset in 0x314, 0x3B4) {
        if ([BitConverter]::ToUInt32($menuMeta, $offset) -ne [Convert]::ToUInt32('9F87FFEF', 16)) {
            throw 'Die erwartete SVC-Maske fehlt'
        }
        $menuMeta[$offset + 2] = $menuMeta[$offset + 2] -bor 0x10
    }
    [IO.File]::WriteAllBytes($menuMetaPath, $menuMeta)
    $entry = $release.GetEntry('atmosphere/contents/0100000000001000/exefs.nsp')
    [IO.Compression.ZipFileExtensions]::ExtractToFile($entry, (Join-Path $backend 'uSystem.exefs.nsp'))
} finally {
    $release.Dispose()
}

$manifest = foreach ($directory in $front, $backend) {
    Get-ChildItem -LiteralPath $directory -File | Sort-Object Name | ForEach-Object {
        "$((Get-FileHash -LiteralPath $_.FullName).Hash) *$((Split-Path $directory -Leaf))/$($_.Name)"
    }
}
$manifest | Set-Content -LiteralPath (Join-Path $run 'SHA256SUMS.txt') -Encoding ascii
$manifest
