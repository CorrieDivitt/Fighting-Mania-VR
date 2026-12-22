# Fighting Mania VR F4: sends the two big game data files (main_flash.bin 16 MB, card1.bin 32 MB) to ~/fightingmania/data on the Steam Frame,
# only when they are missing there or their checksum differs. Run by push_frame_flat_data.bat. One password prompt to check, a second to send.
param([string]$Address = "", [switch]$DryRun)
if ($Address -eq "--dry-run") { $DryRun = $true; $Address = "" }
$ErrorActionPreference = "Stop"
$src = "F:\FightingMania\repo\data573"
$names = "main_flash.bin", "card1.bin"
foreach ($n in $names) { if (-not (Test-Path (Join-Path $src $n))) { Write-Host "MISSING: $src\$n"; exit 1 } }
if (-not (Get-Command ssh -ErrorAction SilentlyContinue)) { Write-Host "ssh was not found."; exit 1 }
if (-not (Get-Command scp -ErrorAction SilentlyContinue)) { Write-Host "scp was not found."; exit 1 }
$local = @{}
foreach ($n in $names) { $local[$n] = (Get-FileHash -Algorithm MD5 -LiteralPath (Join-Path $src $n)).Hash.ToLower(); Write-Host ("{0}  {1}" -f $local[$n], $n) }
if ($DryRun) { Write-Host "Dry run: files and ssh found, checksums above. Nothing was sent."; exit 0 }
if (-not $Address) { Write-Host "Usage: push_frame_flat_data.bat address"; exit 1 }
Write-Host "Checking what the headset has (type its password)"
$remote = ssh "steamos@$Address" "mkdir -p ~/fightingmania/data && cd ~/fightingmania/data && md5sum main_flash.bin card1.bin 2>/dev/null"
if ($LASTEXITCODE -eq 255) { Write-Host "FAILED: could not connect to the headset."; exit 1 }
$have = @{}
foreach ($l in $remote) { if ($l -match '^([0-9a-f]{32})\s+\*?(.+)$') { $have[$Matches[2].Trim()] = $Matches[1] } }
$send = @($names | Where-Object { $have[$_] -ne $local[$_] })
if ($send.Count -eq 0) { Write-Host "The headset already has both files with the same checksums. Nothing sent."; exit 0 }
Write-Host ("Sending: " + ($send -join ", ") + " (type the password again)")
# scp, not "tar | ssh": Windows PowerShell passes piped data between programs as text and corrupts binary files.
$files = @($send | ForEach-Object { Join-Path $src $_ })
& scp @files "steamos@${Address}:fightingmania/data/"
if ($LASTEXITCODE -ne 0) { Write-Host "FAILED: the copy did not finish (scp exit $LASTEXITCODE). Run this again."; exit 1 }
Write-Host "Done: copied. run_frame_flat.bat checks the checksums on the headset before it starts the game."
exit 0
