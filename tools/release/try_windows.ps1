# SPDX-License-Identifier: AGPL-3.0-or-later
# Installs PianoForge as its user would, starts what was installed, takes it away again, then does the same with the archive:
#   tools/release/try_windows.ps1 <folder of the files> <version>
param([Parameter(Mandatory)][string]$Files, [Parameter(Mandatory)][string]$Version)
$ErrorActionPreference = "Stop"
$Files = (Resolve-Path $Files).Path

function Start-Tried([string]$What, [string]$Folder) {
    # (a program with windows: PowerShell does not wait for one, nor keeps what it says, unless it is asked to)
    $said = Join-Path $env:TEMP "pianoforge-said.txt"
    $p = Start-Process -FilePath (Join-Path $Folder "PianoForge.exe") -ArgumentList "--moods-check" -Wait -PassThru -RedirectStandardOutput $said
    $text = Get-Content $said -Raw
    if ($p.ExitCode -ne 0 -or $text -notmatch "4 of the gallery") { Write-Host $text; throw "${What}: the application does not start, or its moods are wrong ($($p.ExitCode))" }
    $p = Start-Process -FilePath (Join-Path $Folder "PianoForge.exe") -ArgumentList "--parts-check" -Wait -PassThru -RedirectStandardOutput $said
    if ($p.ExitCode -ne 0) { Get-Content $said; throw "${What}: what is installed with the application is not found" }
    $numbers = & (Join-Path $Folder "pianoforge-stage.exe") --mood-numbers
    if ($LASTEXITCODE -ne 0 -or -not ($numbers -match "video-start")) { throw "${What}: the 3D piano does not start ($LASTEXITCODE)" }
    Write-Host "${What}: starts"
}

$log = Join-Path $env:TEMP "pianoforge-setup.log"
$setup = Start-Process -FilePath "$Files\PianoForge-$Version-setup.exe" -ArgumentList "/VERYSILENT", "/SUPPRESSMSGBOXES", "/NORESTART", "/CURRENTUSER", "/LOG=`"$log`"" -Wait -PassThru
if ($setup.ExitCode -ne 0) { Get-Content $log -Tail 40; throw "The installer failed ($($setup.ExitCode))" }
$installed = Join-Path $env:LOCALAPPDATA "Programs\PianoForge"
Start-Tried "The installer" $installed
$plugin = Join-Path $env:LOCALAPPDATA "Programs\Common\VST3\PianoForge.vst3\Contents\x86_64-win\PianoForge.vst3"
if (-not (Test-Path $plugin)) { throw "The VST3 plugin was not installed ($plugin)" }
$gone = Start-Process -FilePath (Join-Path $installed "unins000.exe") -ArgumentList "/VERYSILENT", "/SUPPRESSMSGBOXES", "/NORESTART" -Wait -PassThru
if ($gone.ExitCode -ne 0) { throw "The uninstaller failed ($($gone.ExitCode))" }
for ($i = 0; $i -lt 40 -and (Test-Path "$installed\PianoForge.exe"); $i++) { Start-Sleep -Milliseconds 250 } # (it ends in a copy of itself)
if (Test-Path "$installed\PianoForge.exe") { throw "PianoForge.exe stays once uninstalled" }
Write-Host "The installer: takes PianoForge away again"

$folder = Join-Path $env:TEMP "pianoforge-archive"
Remove-Item $folder -Recurse -Force -ErrorAction SilentlyContinue
Expand-Archive "$Files\PianoForge-$Version-windows-x64.zip" $folder
Start-Tried "The archive" "$folder\PianoForge-$Version-windows-x64"

Expand-Archive "$Files\PianoForge-$Version-OBS-plugin-windows-x64.zip" $folder
foreach ($file in "bin\64bit\pianoforge-obs.dll", "data\pianoforge-keyboard.effect", "data\pianoforge-hands.effect", "data\locale\en-US.ini", "data\locale\fr-FR.ini") {
    if (-not (Test-Path "$folder\PianoForge-$Version-OBS-plugin-windows-x64\pianoforge-obs\$file")) { throw "The OBS plugin's archive has no $file" }
}
Write-Host "The OBS plugin's archive: whole"
