#!/usr/bin/env bash
#
# Builds Septic Suite and wraps it in a macOS installer: a .pkg inside a .dmg.
#
#   ./scripts/make-installer.sh
#
# Signing and notarization are automatic when the credentials exist:
#
#   Developer ID Application certificate  signs the plugins and apps
#   Developer ID Installer certificate    signs the .pkg
#   a notarytool keychain profile         notarizes and staples the .pkg and .dmg
#
# The certificates are found in your keychain by name. Override them, or name
# the notary profile (default "septic-notary"), with:
#
#   SEPTIC_SIGN_APP="Developer ID Application: Your Name (TEAMID)"
#   SEPTIC_SIGN_INSTALLER="Developer ID Installer: Your Name (TEAMID)"
#   SEPTIC_NOTARY_PROFILE="septic-notary"
#
# Without them you get an unsigned installer, which works on your own Macs
# after right-clicking it and choosing Open.

set -euo pipefail
cd "$(dirname "$0")/.."
root="$(pwd)"

version="$(sed -n 's/^project(SEPTIC_SUITE VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)"
build_dir="${BUILD_DIR:-build-macos}"
dist="$root/dist"
work="$build_dir/installer"
id_prefix="com.lepromatous.septic"

skip_build=false
for argument in "$@"; do
    case "$argument" in
        --skip-build) skip_build=true ;;
        *) echo "Unknown option: $argument" >&2; exit 2 ;;
    esac
done

# ------------------------------------------------------------ credentials

find_identity() {
    security find-identity -v ${2:-} 2>/dev/null | sed -n "s/.*\"\($1[^\"]*\)\".*/\1/p" | head -1
}

sign_app="${SEPTIC_SIGN_APP:-$(find_identity "Developer ID Application" "-p codesigning")}"
sign_installer="${SEPTIC_SIGN_INSTALLER:-$(find_identity "Developer ID Installer")}"
notary_profile="${SEPTIC_NOTARY_PROFILE:-septic-notary}"
notarize=false
if [ -n "$sign_app" ] && [ -n "$sign_installer" ] && xcrun notarytool history --keychain-profile "$notary_profile" >/dev/null 2>&1; then
    notarize=true
fi

echo "Septic Suite $version installer"
echo "  sign plugins:   ${sign_app:-no (unsigned)}"
echo "  sign installer: ${sign_installer:-no (unsigned)}"
echo "  notarize:       $([ "$notarize" = true ] && echo "yes ($notary_profile)" || echo no)"
echo

# ------------------------------------------------------------ build

if [ "$skip_build" = false ]; then
    BUILD_DIR="$build_dir" ./scripts/build-macos.sh --no-copy
fi

rm -rf "$work"
mkdir -p "$work" "$dist"

artefact() { echo "$build_dir/${1// /}_artefacts/Release/$2/$1.$3"; }

stage_au="$work/root-au/Library/Audio/Plug-Ins/Components"
stage_vst3="$work/root-vst3/Library/Audio/Plug-Ins/VST3"
stage_app="$work/root-app/Applications/Septic Suite"
mkdir -p "$stage_au" "$stage_vst3" "$stage_app"

for plugin in "Septic Rig" "Septic Throat"; do
    ditto "$(artefact "$plugin" AU component)" "$stage_au/$plugin.component"
    ditto "$(artefact "$plugin" VST3 vst3)" "$stage_vst3/$plugin.vst3"
    ditto "$(artefact "$plugin" Standalone app)" "$stage_app/$plugin.app"
done

# The walkthrough lives next to the standalone apps, and on the disk image.
guide="docs/Septic-Suite-Walkthrough.pdf"
cp "$guide" "$stage_app/Septic Suite Walkthrough.pdf"

# ------------------------------------------------------------ sign

if [ -n "$sign_app" ]; then
    echo "==> Signing plugins and apps"
    for bundle in "$stage_au"/*.component "$stage_vst3"/*.vst3 "$stage_app"/*.app; do
        codesign --force --deep --timestamp --options runtime --sign "$sign_app" "$bundle"
        codesign --verify --strict "$bundle"
    done
fi

# ------------------------------------------------------------ packages

echo "==> Building packages"
component_package() {
    local name="$1" root="$2" scripts="${3:-}"
    local plist="$work/$name.plist"
    pkgbuild --analyze --root "$root" "$plist" >/dev/null
    # Install exactly where we say, never into an old copy found elsewhere.
    local count
    count=$(/usr/libexec/PlistBuddy -c "Print" "$plist" | grep -c "BundleIsRelocatable" || true)
    for ((i = 0; i < count; i++)); do
        /usr/libexec/PlistBuddy -c "Set :$i:BundleIsRelocatable false" "$plist"
    done
    pkgbuild --root "$root" --component-plist "$plist" --identifier "$id_prefix.$name" \
        --version "$version" --install-location / ${scripts:+--scripts "$scripts"} "$work/$name.pkg" >/dev/null
}

scripts_dir="$work/scripts"
mkdir -p "$scripts_dir"
cp installer/scripts/postinstall "$scripts_dir/postinstall"
chmod +x "$scripts_dir/postinstall"

component_package au "$work/root-au" "$scripts_dir"
component_package vst3 "$work/root-vst3"
component_package app "$work/root-app"

sed -e "s/@VERSION@/$version/g" -e "s/@ID@/$id_prefix/g" installer/distribution.xml > "$work/distribution.xml"

package="$work/Install Septic Suite.pkg"
productbuild --distribution "$work/distribution.xml" --resources installer/resources --package-path "$work" \
    ${sign_installer:+--sign "$sign_installer"} "$package" >/dev/null

if [ "$notarize" = true ]; then
    echo "==> Notarizing the installer (a few minutes)"
    xcrun notarytool submit "$package" --keychain-profile "$notary_profile" --wait
    xcrun stapler staple "$package"
fi

# ------------------------------------------------------------ disk image

echo "==> Building the disk image"
dmg_root="$work/dmg"
mkdir -p "$dmg_root"
cp "$package" "$dmg_root/"
cp installer/ReadMe.txt "$dmg_root/Read Me.txt"
cp "$guide" "$dmg_root/Septic Suite Walkthrough.pdf"
cp "installer/Uninstall Septic Suite.command" "$dmg_root/"
chmod +x "$dmg_root/Uninstall Septic Suite.command"

dmg="$dist/Septic-Suite-$version.dmg"
rm -f "$dmg"
hdiutil create -volname "Septic Suite $version" -srcfolder "$dmg_root" -ov -format UDZO "$dmg" >/dev/null

if [ -n "$sign_app" ]; then
    codesign --force --timestamp --sign "$sign_app" "$dmg"
fi
if [ "$notarize" = true ]; then
    echo "==> Notarizing the disk image"
    xcrun notarytool submit "$dmg" --keychain-profile "$notary_profile" --wait
    xcrun stapler staple "$dmg"
fi

echo
echo "Done: $dmg"
if [ "$notarize" = false ]; then
    echo "This installer is not notarized. On another Mac, right-click 'Install Septic Suite.pkg'"
    echo "and choose Open (or allow it in System Settings > Privacy & Security)."
fi
