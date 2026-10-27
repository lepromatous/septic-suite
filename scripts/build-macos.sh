#!/usr/bin/env bash
#
# Builds Septic Rig and Septic Throat (AU, VST3, Standalone) as universal
# binaries for Apple silicon and Intel, then runs the test suite.
#
#   ./scripts/build-macos.sh            # build, copy plugins to ~/Library, test
#   ./scripts/build-macos.sh --no-copy  # build and test only (used by the installer)
#
# Needs Xcode (or the Command Line Tools) and CMake 3.22+ (brew install cmake).

set -euo pipefail
cd "$(dirname "$0")/.."

copy=ON
for argument in "$@"; do
    case "$argument" in
        --no-copy) copy=OFF ;;
        *) echo "Unknown option: $argument" >&2; exit 2 ;;
    esac
done

build_dir="${BUILD_DIR:-build-macos}"
jobs="$(sysctl -n hw.ncpu 2>/dev/null || echo 8)"

if ! command -v cmake >/dev/null; then
    echo "CMake is needed. Install it with:  brew install cmake" >&2
    exit 1
fi

echo "==> Configuring ($build_dir)"
cmake -S . -B "$build_dir" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
    -DSEPTIC_COPY_PLUGINS="$copy"

echo "==> Building with $jobs jobs (the first build compiles JUCE and takes a few minutes)"
cmake --build "$build_dir" --config Release --parallel "$jobs"

echo "==> Testing"
"$build_dir/SepticTests_artefacts/Release/SepticTests" --check

echo
echo "Built:"
for plugin in "Septic Rig" "Septic Throat"; do
    target="${plugin// /}"
    for format in AU VST3 Standalone; do
        path=$(find "$build_dir/${target}_artefacts/Release/$format" -maxdepth 1 -mindepth 1 2>/dev/null | head -1)
        [ -n "$path" ] && echo "  $path"
    done
done
if [ "$copy" = ON ]; then
    echo
    echo "The plugins were also copied to ~/Library/Audio/Plug-Ins. Restart Logic (or rescan in"
    echo "Logic Pro > Settings > Plug-in Manager) to pick them up."
fi
