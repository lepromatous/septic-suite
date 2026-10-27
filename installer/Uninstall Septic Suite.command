#!/bin/bash
# Removes everything the Septic Suite installer put on this Mac. Your saved
# presets in ~/Library/Application Support/Septic Suite are kept.

echo "This removes Septic Rig and Septic Throat (Audio Unit, VST3 and apps)."
read -r -p "Continue? [y/N] " answer
case "$answer" in
    [yY]*) ;;
    *) echo "Nothing removed."; exit 0 ;;
esac

sudo rm -rf \
    "/Library/Audio/Plug-Ins/Components/Septic Rig.component" \
    "/Library/Audio/Plug-Ins/Components/Septic Throat.component" \
    "/Library/Audio/Plug-Ins/VST3/Septic Rig.vst3" \
    "/Library/Audio/Plug-Ins/VST3/Septic Throat.vst3" \
    "/Applications/Septic Suite"

for id in au vst3 app; do
    sudo pkgutil --forget "com.lepromatous.septic.$id" >/dev/null 2>&1 || true
done
killall -9 AudioComponentRegistrar 2>/dev/null || true

echo "Septic Suite has been removed."
