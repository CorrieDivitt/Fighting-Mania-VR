#!/bin/sh
# build_apk.sh [dev|release]: libmain.so (+ libmain_pm2.so, Punch Mania 2, if ~/qb_pm2 has it) + classes.dex + manifest + icon + bundled files -> signed APK.
#   dev:     debuggable (quest_vr.ps1's run-as works), dev key  -> ~/apk/FightingManiaVR.apk
#   release: not debuggable, release key                       -> ~/apk/FightingManiaVR-release.apk
set -e
KIND=${1:-dev}
A=$HOME/apk; Q=$HOME/q/port/android; U=/mnt/user-data/uploads/FightingMania
rm -rf $A/pkg && mkdir -p $A/pkg/lib/arm64-v8a $A/pkg/res/mipmap $A/pkg/assets/fm/game $A/pkg/assets/fm/game_pm2 $A/pkg/assets/fm/psxrecomp/bios $A/pkg/assets/fm/assets
if [ "$KIND" = release ]; then python3 $Q/make_manifest.py $A/pkg/AndroidManifest.xml --release; else python3 $Q/make_manifest.py $A/pkg/AndroidManifest.xml; fi
python3 $Q/arsc.py $A/pkg/resources.arsc
cp $A/res/ic_launcher.png $A/pkg/res/mipmap/ic_launcher.png
cp $A/java/dex/classes.dex $A/pkg/
cp $HOME/qb/libmain.so $A/pkg/lib/arm64-v8a/
if [ -f $HOME/qb_pm2/libmain.so ]; then cp $HOME/qb_pm2/libmain.so $A/pkg/lib/arm64-v8a/libmain_pm2.so; cp $U/repo/game_pm2/game.toml $A/pkg/assets/fm/game_pm2/; fi
cp $U/work/tmp/bundle/game.toml $A/pkg/assets/fm/game/
cp $U/repo/psxrecomp/bios/700B01.toml $A/pkg/assets/fm/psxrecomp/bios/
cp $U/work/assets_test/* $A/pkg/assets/fm/assets/
OUT=$A/FightingManiaVR.apk; KS=$A/keys/fmvr-dev.keystore; PW=fmvrdev; AL=fmvrdev
if [ "$KIND" = release ]; then OUT=$A/FightingManiaVR-release.apk; KS=$A/keys/fmvr-release.keystore; PW=$(cat $A/keys/release_password.txt); AL=fmvr; fi
rm -f $A/unsigned.apk $OUT
python3 $Q/zipapk.py $A/unsigned.apk $A/pkg
java -jar $U/work/tmp/apksigner.jar sign --ks $KS --ks-pass pass:$PW --key-pass pass:$PW --ks-key-alias $AL \
  --min-sdk-version 32 --v3-signing-enabled true --out $OUT $A/unsigned.apk 2>&1 | grep -v "Picked up" || true
java -jar $U/work/tmp/apksigner.jar verify $OUT 2>&1 | grep -v "Picked up" || true
md5sum $OUT; ls -la $OUT
