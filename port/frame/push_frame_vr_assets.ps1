# Fighting Mania VR F5: sends the VR assets (models, art, hand list) to ~/fightingmania/assets on the Steam Frame, only the files that are
# missing there or whose checksum differs, plus assets.md5 (the list run_vr.sh checks). Run by push_frame_vr_assets.bat.
# One password prompt to check, a second to send (none when everything is already there).
param([string]$Address = "", [switch]$DryRun)
if ($Address -eq "--dry-run") { $DryRun = $true; $Address = "" }
$ErrorActionPreference = "Stop"
$src = "F:\FightingMania\repo\data573"
# what fm_vr.c reads from $FM573_ASSETS: vr_pad_shell/vr_pad_led/vr_glove .fmm, vr_art_topper/vr_art_card .fmt, vr_hands.txt and the
# vr_hand_<name>.fmm files that vr_hands.txt lists. (vr_settings.txt and the logs are the player's own and stay in user/.)
$names = @("vr_pad_shell.fmm", "vr_pad_led.fmm", "vr_pad_shell_low.fmm", "vr_pad_led_low.fmm", "vr_glove.fmm", "vr_art_topper.fmt", "vr_art_card.fmt", "vr_hands.txt")
foreach ($l in (Get-Content -LiteralPath (Join-Path $src "vr_hands.txt"))) { if ($l -match '^\s*(\S+)\s') { $names += "vr_hand_$($Matches[1]).fmm" } }
foreach ($n in $names) { if (-not (Test-Path (Join-Path $src $n))) { Write-Host "MISSING: $src\$n"; exit 1 } }
if (-not (Get-Command ssh -ErrorAction SilentlyContinue)) { Write-Host "ssh was not found."; exit 1 }
if (-not (Get-Command scp -ErrorAction SilentlyContinue)) { Write-Host "scp was not found."; exit 1 }
$local = [ordered]@{}
foreach ($n in $names) { $local[$n] = (Get-FileHash -Algorithm MD5 -LiteralPath (Join-Path $src $n)).Hash.ToLower() }
$total = ($names | ForEach-Object { (Get-Item -LiteralPath (Join-Path $src $_)).Length } | Measure-Object -Sum).Sum
foreach ($n in $names) { Write-Host ("{0}  {1}" -f $local[$n], $n) }
Write-Host ("{0} files, {1:N1} MB" -f $names.Count, ($total / 1MB))
$manifest = ((($names | ForEach-Object { $local[$_] + "  " + $_ }) -join "`n") + "`n")
$stage = Join-Path $env:TEMP "fm_vr_assets_stage"
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory -Path $stage | Out-Null
[IO.File]::WriteAllText((Join-Path $stage "assets.md5"), $manifest)
$localManifest = (Get-FileHash -Algorithm MD5 -LiteralPath (Join-Path $stage "assets.md5")).Hash.ToLower()
if ($DryRun) { Write-Host "Dry run: files and ssh found, checksums above, assets.md5 would be:"; Write-Host $manifest; Write-Host "Nothing was sent."; exit 0 }
if (-not $Address) { Write-Host "Usage: push_frame_vr_assets.bat address"; exit 1 }
Write-Host "Checking what the headset has (type its password)"
$remote = ssh "steamos@$Address" ("mkdir -p ~/fightingmania/assets && cd ~/fightingmania/assets && md5sum assets.md5 " + ($names -join " ") + " 2>/dev/null")
if ($LASTEXITCODE -eq 255) { Write-Host "FAILED: could not connect to the headset."; exit 1 }
$have = @{}
foreach ($l in $remote) { if ($l -match '^([0-9a-f]{32})\s+\*?(.+)$') { $have[$Matches[2].Trim()] = $Matches[1] } }
$send = @($names | Where-Object { $have[$_] -ne $local[$_] })
$sendManifest = ($have["assets.md5"] -ne $localManifest)
if ($send.Count -eq 0 -and -not $sendManifest) { Write-Host "The headset already has all VR assets with the same checksums. Nothing sent."; exit 0 }
Write-Host ("Sending: " + ($send -join ", ") + $(if ($sendManifest) { " + assets.md5" } else { "" }) + " (type the password again)")
# scp, not "tar | ssh": Windows PowerShell passes piped data between programs as text and corrupts binary files.
$files = @($send | ForEach-Object { Join-Path $src $_ })
if ($sendManifest) { $files += (Join-Path $stage "assets.md5") }
& scp @files "steamos@${Address}:fightingmania/assets/"
if ($LASTEXITCODE -ne 0) { Write-Host "FAILED: the copy did not finish (scp exit $LASTEXITCODE). Run this again."; exit 1 }
Remove-Item -Recurse -Force $stage
Write-Host "Done: copied. run_frame_vr.bat checks the checksums on the headset before it starts the game."
exit 0
