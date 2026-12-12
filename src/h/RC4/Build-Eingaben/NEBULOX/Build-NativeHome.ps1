[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$ULaunchRelease,
    [string]$DevkitPro = 'C:\devkitPro',
    [string]$Git = 'C:\Program Files\Git\cmd\git.exe',
    [ValidatePattern('^[a-zA-Z0-9][a-zA-Z0-9-]{0,39}$')][string]$RunName = 'v0-0-1'
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$baselineDirectory = Join-Path $PSScriptRoot '..\baseline\backup-0.1.12'
$baseline = Join-Path $baselineDirectory 'NEBULOX-0.1.12-Quellstand.zip'
$baselineHash = '9E6E03325A12734B3400EFA6A534CB1263A6DEEC3BA0575E5ADE8759176C6C0A'
if (-not (Test-Path -LiteralPath $baseline -PathType Leaf)) {
    # The public HOME input excludes the icon used only by the legacy NRO builder.
    $baseline = Join-Path $baselineDirectory 'NEBULOX-0.1.12-HOME-Quellstand.zip'
    $baselineHash = '5708D548E2B12B7CAB34D2571551CC679AD32A2B51ABF990DF8F82E7AE991D4F'
}
$checks = [ordered]@{}
$checks[$baseline] = $baselineHash
$checks[$ULaunchRelease] = 'F17A3BBF2736611361CD957B2A94E8968D4035183DC7B0B57F6D5EE68FD5FB22'
foreach ($file in $checks.Keys) {
    if ((Get-FileHash -LiteralPath $file).Hash -cne $checks[$file]) {
        throw "Falscher Eingabestand: $file"
    }
}

function Invoke-NativeTool([string]$Program, [string[]]$CommandArgs) {
    & $Program @CommandArgs
    if ($LASTEXITCODE -ne 0) { throw "$Program lieferte Exitcode $LASTEXITCODE." }
}

$run = Join-Path $PSScriptRoot "build\$RunName"
if (Test-Path -LiteralPath $run) { throw "Der lokale Ausgabelauf existiert bereits: $run" }
$source = Join-Path $run 'source'
$front = Join-Path $run 'frontend'
$backend = Join-Path $run 'backend-reference'
New-Item -ItemType Directory -Path $front, $backend | Out-Null
[IO.Compression.ZipFile]::ExtractToDirectory($baseline, $source)
$changes = Join-Path $PSScriptRoot 'dashboard-native.patch'
$patchedFiles = 'source\main.cpp', 'source\premium_data.cpp', 'source\library.cpp', 'source\library.hpp',
    'source\management.cpp', 'source\management.hpp', 'source\management_worker.cpp', 'source\management_worker.hpp'
$before = @{}
foreach ($relative in $patchedFiles) {
    $before[$relative] = (Get-FileHash -LiteralPath (Join-Path $source $relative)).Hash
}

# Give git apply its own repository root. Running it in a subdirectory of the
# experiment repository silently skips paths outside that working prefix.
Invoke-NativeTool $Git @('-C', $source, 'init', '--quiet')
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', $changes)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $changes)
foreach ($relative in $patchedFiles) {
    if ((Get-FileHash -LiteralPath (Join-Path $source $relative)).Hash -ceq $before[$relative]) {
        throw "Der native Patch hat $relative nicht geändert."
    }
}
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $changes)

# Apply the visual experiment on top of the original shared-cheats dashboard.
$theme = Join-Path $PSScriptRoot 'theme'
$themePatch = Join-Path $theme 'dashboard-theme.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', $themePatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $themePatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $themePatch)
foreach ($file in Get-ChildItem -LiteralPath $theme -File) {
    if ($file.Extension -in '.cpp', '.hpp') {
        $themeSource = [IO.File]::ReadAllText($file.FullName).Replace("`r`n", "`n")
        [IO.File]::WriteAllText((Join-Path (Join-Path $source 'source') $file.Name), $themeSource)
    }
}
Copy-Item -LiteralPath (Join-Path $theme 'assets') -Destination (Join-Path $source 'romfs\themes') -Recurse

$repairPatch = Join-Path $PSScriptRoot 'fix\dashboard-repair.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', $repairPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $repairPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $repairPatch)

$focusPatch = Join-Path $PSScriptRoot 'fix\dashboard-cheat-focus.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', $focusPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $focusPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $focusPatch)

$controlsTabPatch = Join-Path $PSScriptRoot 'fix\dashboard-controls-tabs.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $controlsTabPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $controlsTabPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $controlsTabPatch)

$performancePatch = Join-Path $PSScriptRoot 'fix\dashboard-performance-cooling.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $performancePatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $performancePatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $performancePatch)

$missionVersionPatch = Join-Path $PSScriptRoot 'fix\dashboard-missioncontrol-version.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $missionVersionPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $missionVersionPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $missionVersionPatch)

$supportPatch = Join-Path $PSScriptRoot 'fix\dashboard-support-links.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $supportPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $supportPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $supportPatch)

$installerPatch = Join-Path $PSScriptRoot 'fix\dashboard-module-install.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $installerPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $installerPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $installerPatch)

$clockResetPatch = Join-Path $PSScriptRoot 'fix/dashboard-clock-reset.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $clockResetPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $clockResetPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $clockResetPatch)

$clockUsbPatch = Join-Path $PSScriptRoot 'fix/dashboard-clock-usb.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $clockUsbPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $clockUsbPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $clockUsbPatch)

$homebrewUsbPatch = Join-Path $PSScriptRoot 'fix/dashboard-homebrew-usb.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $homebrewUsbPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $homebrewUsbPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $homebrewUsbPatch)

$fanControlPatch = Join-Path $PSScriptRoot 'fix/dashboard-fan-control.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $fanControlPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $fanControlPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $fanControlPatch)

$backNavigationPatch = Join-Path $PSScriptRoot 'fix/dashboard-back-navigation.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $backNavigationPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $backNavigationPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $backNavigationPatch)

$networkPatch = Join-Path $PSScriptRoot 'fix/dashboard-network-settings.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $networkPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $networkPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $networkPatch)

$networkUsbPinPatch = Join-Path $PSScriptRoot 'fix/dashboard-network-usb-pin.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $networkUsbPinPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $networkUsbPinPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $networkUsbPinPatch)

$gameManagementPatch = Join-Path $PSScriptRoot 'fix/dashboard-game-management.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $gameManagementPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $gameManagementPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $gameManagementPatch)

$overclockPinPatch = Join-Path $PSScriptRoot 'fix/dashboard-overclock-pin-navigation.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $overclockPinPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $overclockPinPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $overclockPinPatch)

$uninstallLaunchHomebrewPatch = Join-Path $PSScriptRoot 'fix/dashboard-uninstall-launch-homebrew.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $uninstallLaunchHomebrewPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $uninstallLaunchHomebrewPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $uninstallLaunchHomebrewPatch)

$saveModPatch = Join-Path $PSScriptRoot 'fix/dashboard-save-mod-tools.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $saveModPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $saveModPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $saveModPatch)

$cinematicHomePatch = Join-Path $PSScriptRoot 'fix/dashboard-cinematic-home.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $cinematicHomePatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $cinematicHomePatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $cinematicHomePatch)

$detailMenuGlassPatch = Join-Path $PSScriptRoot 'fix/dashboard-detail-menu-glass.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $detailMenuGlassPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $detailMenuGlassPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $detailMenuGlassPatch)

$coverPrintPatch = Join-Path $PSScriptRoot 'fix/dashboard-cover-print.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $coverPrintPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $coverPrintPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $coverPrintPatch)

$recorderPatch = Join-Path $PSScriptRoot 'fix/dashboard-recorder-25fps.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $recorderPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $recorderPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $recorderPatch)

$cheatWorkflowPatch = Join-Path $PSScriptRoot 'fix/dashboard-cheat-workflow.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $cheatWorkflowPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $cheatWorkflowPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $cheatWorkflowPatch)

$cheatPreviewPatch = Join-Path $PSScriptRoot 'fix/dashboard-cheat-preview.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $cheatPreviewPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $cheatPreviewPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $cheatPreviewPatch)

$cheatActionFocusPatch = Join-Path $PSScriptRoot 'fix/dashboard-cheat-action-focus.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $cheatActionFocusPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $cheatActionFocusPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $cheatActionFocusPatch)

$modManagerPatch = Join-Path $PSScriptRoot 'fix/dashboard-mod-manager.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $modManagerPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $modManagerPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $modManagerPatch)

$startSummaryPatch = Join-Path $PSScriptRoot 'fix/dashboard-start-summary.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $startSummaryPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $startSummaryPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $startSummaryPatch)

$networkShieldPatch = Join-Path $PSScriptRoot 'fix/dashboard-network-shield.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $networkShieldPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $networkShieldPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $networkShieldPatch)

$coverDnsPatch = Join-Path $PSScriptRoot 'fix/dashboard-cover-fill-dns-feedback.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $coverDnsPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $coverDnsPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $coverDnsPatch)

$recordingHandoffPatch = Join-Path $PSScriptRoot 'fix/dashboard-recording-handoff.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $recordingHandoffPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $recordingHandoffPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $recordingHandoffPatch)

$modProgressPatch = Join-Path $PSScriptRoot 'fix/dashboard-mod-progress.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $modProgressPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $modProgressPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $modProgressPatch)

$recordingPrelaunchPatch = Join-Path $PSScriptRoot 'fix/dashboard-recording-prelaunch.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $recordingPrelaunchPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $recordingPrelaunchPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $recordingPrelaunchPatch)

$modZipPreviewPatch = Join-Path $PSScriptRoot 'fix/dashboard-mod-zip-preview.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $modZipPreviewPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $modZipPreviewPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $modZipPreviewPatch)

$localizationPatch = Join-Path $PSScriptRoot 'fix/dashboard-localization.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $localizationPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $localizationPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $localizationPatch)

$cheatBulkOffPatch = Join-Path $PSScriptRoot 'fix/dashboard-cheat-bulk-off.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $cheatBulkOffPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $cheatBulkOffPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $cheatBulkOffPatch)

$storageCenterPatch = Join-Path $PSScriptRoot 'fix/dashboard-storage-center.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $storageCenterPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $storageCenterPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $storageCenterPatch)

$storageDisplayPatch = Join-Path $PSScriptRoot 'fix/dashboard-storage-display.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $storageDisplayPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $storageDisplayPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $storageDisplayPatch)

$favoritesPatch = Join-Path $PSScriptRoot 'fix/dashboard-game-favorites.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $favoritesPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $favoritesPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $favoritesPatch)

$cheatReadPatch = Join-Path $PSScriptRoot 'fix/dashboard-cheat-read-feedback.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $cheatReadPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $cheatReadPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $cheatReadPatch)

$buttonGlassPatch = Join-Path $PSScriptRoot 'fix/dashboard-button-glass.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $buttonGlassPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $buttonGlassPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $buttonGlassPatch)

$gamecardPatch = Join-Path $PSScriptRoot 'fix/dashboard-gamecard-design-focus.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $gamecardPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $gamecardPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $gamecardPatch)

$gameCardLibraryPatch = Join-Path $PSScriptRoot 'fix/dashboard-gamecard-library.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $gameCardLibraryPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $gameCardLibraryPatch)

$gameCardManagementPatch = Join-Path $PSScriptRoot 'fix/dashboard-gamecard-management.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $gameCardManagementPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $gameCardManagementPatch)

$sdPathsPatch = Join-Path $PSScriptRoot 'fix/dashboard-sd-paths.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $sdPathsPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $sdPathsPatch)

$updateInventoryPatch = Join-Path $PSScriptRoot 'fix/dashboard-update-inventory.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $updateInventoryPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $updateInventoryPatch)

$expansionPatch = Join-Path $PSScriptRoot 'fix/dashboard-expansion.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $expansionPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $expansionPatch)

$fileManagerPinPatch = Join-Path $PSScriptRoot 'fix/dashboard-file-manager-pin.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $fileManagerPinPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $fileManagerPinPatch)

$dashboard = Join-Path $source 'source/main.cpp'
$contents = [IO.File]::ReadAllText($dashboard)
if (!$contents.Contains('"0.1.12 · Homebrew-Dashboard"') -or !$contents.Contains('infoLine("Version", "0.1.12",')) {
    throw 'Versionsanzeigen des Dashboards fehlen.'
}
$contents = '#include "release_version.hpp"' + [Environment]::NewLine + $contents
$contents = $contents.Replace('"0.1.12 · Homebrew-Dashboard"', 'NEBULOX_RELEASE_VERSION " · Homebrew-Dashboard"')
$contents = $contents.Replace('infoLine("Version", "0.1.12",', 'infoLine("Version", NEBULOX_RELEASE_VERSION,')
[IO.File]::WriteAllText($dashboard, $contents)

$launchFeedbackPatch = Join-Path $PSScriptRoot 'fix/dashboard-launch-feedback.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $launchFeedbackPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $launchFeedbackPatch)

$statisticsUploadPatch = Join-Path $PSScriptRoot 'fix/dashboard-statistics-upload.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $statisticsUploadPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $statisticsUploadPatch)

$creditsPatch = Join-Path $PSScriptRoot 'fix/dashboard-credits.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $creditsPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $creditsPatch)

$controllerHotfixPatch = Join-Path $PSScriptRoot 'fix/dashboard-controller-hotfix.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $controllerHotfixPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $controllerHotfixPatch)

$controllerDiagnosticsPatch = Join-Path $PSScriptRoot 'fix/dashboard-controller-diagnostics.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $controllerDiagnosticsPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $controllerDiagnosticsPatch)

$homeInitializationPatch = Join-Path $PSScriptRoot 'fix/dashboard-home-initialization.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $homeInitializationPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $homeInitializationPatch)

$saveTransferPatch = Join-Path $PSScriptRoot 'fix/dashboard-save-transfer.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $saveTransferPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $saveTransferPatch)

$shieldV2Patch = Join-Path $PSScriptRoot 'fix/dashboard-network-shield-v2.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $shieldV2Patch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $shieldV2Patch)

$shieldActivePatch = Join-Path $PSScriptRoot 'fix/dashboard-network-shield-active.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $shieldActivePatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $shieldActivePatch)

$shieldNativePatch = Join-Path $PSScriptRoot 'fix/dashboard-network-shield-native.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $shieldNativePatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $shieldNativePatch)

$albumGalleryPatch = Join-Path $PSScriptRoot 'fix/dashboard-album-gallery.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $albumGalleryPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $albumGalleryPatch)

$shieldStandbyPatch = Join-Path $PSScriptRoot 'fix/dashboard-shield-standby.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $shieldStandbyPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $shieldStandbyPatch)

$appletReturnPatch = Join-Path $PSScriptRoot 'fix/dashboard-applet-return-focus.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $appletReturnPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $appletReturnPatch)

$parentalPatch = Join-Path $PSScriptRoot 'fix/dashboard-parental-controls.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $parentalPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $parentalPatch)

$musicInternetPatch = Join-Path $PSScriptRoot 'fix/dashboard-music-internet.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $musicInternetPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $musicInternetPatch)

$parentalOverviewPatch = Join-Path $PSScriptRoot 'fix/dashboard-parental-overview.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $parentalOverviewPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $parentalOverviewPatch)

$releaseHardwarePatch = Join-Path $PSScriptRoot 'fix/dashboard-release-hardware.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $releaseHardwarePatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $releaseHardwarePatch)

$networkCorrectionPatch = Join-Path $PSScriptRoot 'fix/dashboard-release-network.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $networkCorrectionPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $networkCorrectionPatch)

$wifiIndicatorPatch = Join-Path $PSScriptRoot 'fix/dashboard-release-wifi-indicator.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $wifiIndicatorPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $wifiIndicatorPatch)

$wifiAutoconnectPatch = Join-Path $PSScriptRoot 'fix/dashboard-release-wifi-autoconnect.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $wifiAutoconnectPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $wifiAutoconnectPatch)

$wifiScanPatch = Join-Path $PSScriptRoot 'fix/dashboard-release-wifi-scan.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $wifiScanPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $wifiScanPatch)

$cleanWifiPatch = Join-Path $PSScriptRoot 'fix/dashboard-release-clean-wifi.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $cleanWifiPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $cleanWifiPatch)

$internetStatusPatch = Join-Path $PSScriptRoot 'fix/dashboard-release-internet-status.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $internetStatusPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $internetStatusPatch)

$hardwareRegressionPatch = Join-Path $PSScriptRoot 'fix/dashboard-hardware-regression.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $hardwareRegressionPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $hardwareRegressionPatch)

$coverTouchPatch = Join-Path $PSScriptRoot 'fix/dashboard-cover-touch.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $coverTouchPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $coverTouchPatch)

$cheatTemperaturePatch = Join-Path $PSScriptRoot 'fix/dashboard-cheat-temperature.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $cheatTemperaturePatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $cheatTemperaturePatch)

$tvSizePatch = Join-Path $PSScriptRoot 'fix/dashboard-tv-size.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $tvSizePatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $tvSizePatch)
$characterEditionPatch = Join-Path $PSScriptRoot 'fix/dashboard-character-edition.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $characterEditionPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $characterEditionPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $characterEditionPatch)

$themeCenterPatch = Join-Path $PSScriptRoot 'fix/dashboard-theme-center-layout.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $themeCenterPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $themeCenterPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $themeCenterPatch)

$batteryChargePatch = Join-Path $PSScriptRoot 'fix/dashboard-battery-charge.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $batteryChargePatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $batteryChargePatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $batteryChargePatch)

$finalNavigationPatch = Join-Path $PSScriptRoot 'fix/dashboard-final-navigation.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $finalNavigationPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $finalNavigationPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $finalNavigationPatch)
$updateManagerPatch = Join-Path $PSScriptRoot 'fix/dashboard-permanent-update.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $updateManagerPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $updateManagerPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $updateManagerPatch)
$genesisNamePatch = Join-Path $PSScriptRoot 'fix/dashboard-genesis-name.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $genesisNamePatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $genesisNamePatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $genesisNamePatch)
$pyroPatch = Join-Path $PSScriptRoot 'fix/dashboard-pyro.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $pyroPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $pyroPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $pyroPatch)
$gridPatch = Join-Path $PSScriptRoot 'fix/dashboard-glass-grid-parental.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $gridPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $gridPatch)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--reverse', '--check', $gridPatch)

$rc2 = Join-Path $PSScriptRoot 'fix/rc2-native-settings.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $rc2)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $rc2)

$rc3 = Join-Path $PSScriptRoot 'fix/rc3-save-deletion.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $rc3)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $rc3)

$rc4 = Join-Path $PSScriptRoot 'fix/rc4-user-management.patch'
Invoke-NativeTool $Git @('-C', $source, 'apply', '--check', '--whitespace=error', $rc4)
Invoke-NativeTool $Git @('-C', $source, 'apply', '--verbose', $rc4)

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
