# install_to_quest.ps1 - Fighting Mania VR: install the game on a Meta Quest (2026-11-24).
#
# What it does:
#   1. finds adb (your PATH, the Android SDK, SideQuest's own copy, or a platform-tools folder next to this script)
#   2. makes the game files from your MAME set with FightingManiaVR-setup.exe (or takes a folder setup already made)
#   3. installs FightingManiaVR.apk on the headset
#   4. starts the app once so it makes its import folder, then copies your game files into it
#   5. starts the game: the app checks every file and moves it into its own storage
#
# Usage (from a PowerShell window in this folder):
#   .\install_to_quest.ps1 -Mame "D:\MAME\roms"        your MAME files: fghtmn.zip, sys573.zip and 918xxb02.chd
#   .\install_to_quest.ps1 -Data "D:\FMVR\gamefiles"   a folder FightingManiaVR-setup already filled
#   .\install_to_quest.ps1 -ApkOnly                    just install or update the app (game files already on the headset)
# Optional: -Apk <path> (default: FightingManiaVR.apk next to this script).
#
# The headset must be in developer mode and connected by USB, with "Allow USB debugging" accepted inside the headset.
param([string]$Mame = "", [string]$Data = "", [string]$Apk = "", [switch]$ApkOnly)
$ErrorActionPreference = "Continue"
$pkg  = "com.corriedivitt.fightingmaniavr"
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$imp  = "/sdcard/Android/data/$pkg/files/import"
if (-not $Apk) { $Apk = Join-Path $here "FightingManiaVR.apk" }
$names = "main_flash.bin","card1.bin","cart_eeprom.bin","cart_id.bin","h8_response.bin","700b01.22g","GQ918_EAA_main.exe","m48t58.bin"

function Fail($msg) { Write-Host ""; Write-Host "STOPPED: $msg" -ForegroundColor Red; exit 1 }

# 1. adb
$adb = $null
foreach ($c in @((Get-Command adb.exe -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty Source),
                 "$here\platform-tools\adb.exe",
                 "$env:LOCALAPPDATA\Android\Sdk\platform-tools\adb.exe",
                 "$env:APPDATA\SideQuest\platform-tools\adb.exe",
                 "$env:LOCALAPPDATA\Programs\SideQuest\resources\app.asar.unpacked\build\platform-tools\adb.exe")) {
    if ($c -and (Test-Path $c)) { $adb = $c; break }
}
if (-not $adb) { Fail "adb.exe not found. Install SideQuest (it brings adb), or put Google's platform-tools folder next to this script." }
Write-Host "adb: $adb"
$dev = (& $adb devices) | Select-Object -Skip 1 | Where-Object { $_.Trim() }
if (-not $dev) { Fail "no headset found. Connect the Quest by USB, put it on, and accept 'Allow USB debugging'." }
if ($dev -match "unauthorized") { Fail "the headset has not allowed USB debugging yet: put it on and accept the prompt, then run this again." }
Write-Host "Headset: $($dev -join ', ')"

# 2. game files
$files = $null
if (-not $ApkOnly) {
    if ($Mame) {
        $setup = Join-Path $here "FightingManiaVR-setup.exe"
        if (-not (Test-Path $setup)) { Fail "FightingManiaVR-setup.exe is not next to this script." }
        $files = Join-Path $env:TEMP "FightingManiaVR-gamefiles"
        New-Item -ItemType Directory -Force $files | Out-Null
        Write-Host "Making the game files from $Mame ..."
        & $setup $Mame $files
        if ($LASTEXITCODE -ne 0) { Fail "setup could not make the game files from $Mame (see above)." }
    } elseif ($Data) {
        $files = $Data
    } else {
        Fail "say where your game files are: -Mame <folder with fghtmn.zip, sys573.zip, 918xxb02.chd> or -Data <folder setup filled>. (-ApkOnly just installs the app.)"
    }
    foreach ($n in $names) {
        if ($n -ne "m48t58.bin" -and -not (Test-Path (Join-Path $files $n))) { Fail "$n is missing in $files." }
    }
}

# 3. install
if (-not (Test-Path $Apk)) { Fail "$Apk not found." }
Write-Host "Installing $Apk ..."
$inst = (& $adb install -r $Apk 2>&1 | Out-String)
Write-Host $inst.Trim()
if ($inst -match "INSTALL_FAILED_UPDATE_INCOMPATIBLE|signatures do not match|INCONSISTENT_CERTIFICATES") {
    Write-Host ""
    Write-Host "A different build of Fighting Mania VR is on the headset (signed by someone else)." -ForegroundColor Yellow
    Write-Host "Replacing it removes its saved settings, scores and game files." -ForegroundColor Yellow
    $a = Read-Host "Replace it? (y/N)"
    if ($a -ne "y" -and $a -ne "Y") { Fail "left the old build in place." }
    & $adb uninstall $pkg
    $inst = (& $adb install $Apk 2>&1 | Out-String)
    Write-Host $inst.Trim()
}
if ($inst -notmatch "Success") { Fail "the APK did not install." }
if ($ApkOnly) { Write-Host "Installed. Start Fighting Mania VR from Library > Unknown Sources."; exit 0 }

# 4. the app makes its own import folder (a folder adb made would not be readable by the app)
Write-Host "Starting the app once so it makes its folders..."
& $adb shell am start -n "$pkg/.FightingManiaActivity" | Out-Null
$ok = $false
for ($i = 0; $i -lt 30; $i++) {
    Start-Sleep -Seconds 1
    $r = (& $adb shell "ls -d $imp 2>/dev/null")
    if ($r -and $r.Trim() -eq $imp) { $ok = $true; break }
}
& $adb shell am force-stop $pkg
if (-not $ok) { Fail "the app did not make $imp. Put the headset on (it may be waiting for you) and run this again." }

Write-Host "Copying your game files to the headset..."
foreach ($n in $names) {
    $f = Join-Path $files $n
    if (Test-Path $f) { & $adb push $f "$imp/" }
}

# 5. start: the app checks the files and takes them in
Write-Host "Starting Fighting Mania VR. It checks the files first (a few seconds)."
& $adb shell am start -n "$pkg/.FightingManiaActivity" | Out-Null
Start-Sleep -Seconds 8
Write-Host ""
& $adb shell cat "$imp/STATUS.txt"
Write-Host ""
Write-Host "Done. Put the headset on. Next time just start Fighting Mania VR from Library > Unknown Sources."
