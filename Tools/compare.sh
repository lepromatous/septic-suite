#!/usr/bin/env bash
# Renders every test DI through Septic Rig (from this tree) with the given
# settings and compares each against renders/ref/<riff>-*.wav (see Tools/README.md).
#   Tools/compare.sh label [SepticRender args...]
set -euo pipefail
label=$1; shift
R=${SEPTIC_RENDER:-build-dev/SepticRender_artefacts/Release/SepticRender}
PY=${PYTHON:-python3}
mkdir -p "renders/$label"
for d in ${RIFFS:-death black sludge crust}; do
    "$R" --plugin rig "$@" --in "renders/di/$d.wav" --out "renders/$label/$d.wav" 2>/dev/null
done
for d in ${RIFFS:-death black sludge crust}; do
    ref=$(ls renders/ref/"$d"-*.wav | head -1)
    "$PY" Tools/analyze.py --ref "$ref" "renders/$label/$d.wav" | sed -n '3p;7p'
done
