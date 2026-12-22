# Writes data.md5 (md5sum format, LF) for the headset's check of ~/fightingmania/data. Used by run_frame_flat.bat.
param([string]$Repo, [string]$Out)
$ErrorActionPreference = "Stop"
$map = [ordered]@{
  'data573/main_flash.bin' = 'main_flash.bin'; 'data573/card1.bin' = 'card1.bin'; 'data573/cart_eeprom.bin' = 'cart_eeprom.bin'
  'data573/cart_id.bin' = 'cart_id.bin'; 'data573/h8_response.bin' = 'h8_response.bin'; 'data573/m48t58.bin' = 'm48t58.bin'
  'psxrecomp/bios/700b01.22g' = '700b01.22g'; 'psxrecomp/bios/700B01.toml' = 'psxrecomp/bios/700B01.toml'
  'game/game.toml' = 'game/game.toml'; 'game/GQ918_EAA_main.exe' = 'game/GQ918_EAA_main.exe' }
$o = foreach ($k in $map.Keys) { (Get-FileHash -Algorithm MD5 -LiteralPath (Join-Path $Repo $k)).Hash.ToLower() + '  ' + $map[$k] }
[IO.File]::WriteAllText($Out, (($o -join "`n") + "`n"))
