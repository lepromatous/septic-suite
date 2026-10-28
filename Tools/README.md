# Listening tools

Offline tools for hearing and measuring what the plugins do, and for comparing them against
other amp sims on exactly the same performance.

## Setup

```bash
cmake -S . -B build-dev -DCMAKE_BUILD_TYPE=Release -DSEPTIC_COPY_PLUGINS=OFF
cmake --build build-dev --target SepticRender
python3 -m venv .venv && .venv/bin/pip install numpy scipy matplotlib soundfile
.venv/bin/python Tools/make_test_di.py renders/di
```

`make_test_di.py` needs Logic Pro's Alchemy sample library (it builds the riffs from Apple's
clean guitar and vocal recordings). Renders go in `renders/`, which git ignores; keep them
local, since the source samples are Apple's.

## Rendering

```bash
R=build-dev/SepticRender_artefacts/Release/SepticRender
$R --plugin rig --presets                                   # list factory presets
$R --plugin rig --preset 8 --in renders/di/death.wav --out renders/mass-grave.wav
$R --plugin rig --set channel=1 --set gain=8 --set cab=1 --in renders/di/death.wav --out renders/try.wav
$R --plugin throat --preset 0 --in renders/di/vocal.wav --out renders/growl.wav
$R --plugin "Some Amp Sim" --params                         # list another plugin's parameters
$R --plugin "Some Amp Sim" --in renders/di/death.wav --out renders/ref/death-ref.wav
$R --dump-cabs renders/cabs                                 # the built-in cab IRs as WAV
```

Septic parameters take real units (`gain=8`, `tight=120`). Another plugin's parameters are
set by name with their own value text, or normalised with an `n` suffix
(`--set "Gate Active=0n"`). The renderer waits for a plugin to finish loading its IRs and
models before the take starts, and removes the plugin's latency from the output.

## Comparing

```bash
.venv/bin/python Tools/analyze.py --ref renders/ref/death-ref.wav renders/mass-grave.wav --plot compare.png
PYTHON=.venv/bin/python Tools/compare.sh trial --preset 0   # every riff against renders/ref/<riff>-*.wav
```

`analyze.py` prints the level, peak and crest factor of the playing (silence excluded), energy
per band, and a loudness-matched third-octave spectrum against the reference, so a tone that
is only louder doesn't look different. `--plot` adds the spectra and a spectrogram of each
file.

What the numbers caught while voicing 2.0, and what to watch for:

- **Crest factor** of the amp alone (cab off) under about 6 dB means the amp is squashing the
  signal into a square wave: buzzy and lifeless. 9–13 dB is where good high-gain amps sit.
- **630 Hz–1.6 kHz** more than 4–5 dB above the reference reads as boxy and nasal.
- **4–8 kHz** well below the reference reads as dull or blanket-muffled; above it, fizzy.
