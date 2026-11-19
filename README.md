<div align="center">

# SEPTIC SUITE

**Extreme-gain guitar and vocal processing for death metal, sludge and crust punk.**

Two Audio Unit / VST3 plugins for Logic Pro and other hosts on macOS, built for very low tunings and very high gain.

**[Read the walkthrough and user guide (PDF)](docs/Septic-Suite-Walkthrough.pdf)**

![Septic Rig](docs/images/septic-rig.png)

</div>

---

## Contents

- [The plugins](#the-plugins)
- [Septic Rig: guitar](#septic-rig-guitar)
- [Captures and TONE3000](#captures-and-tone3000)
- [Septic Throat: vocals](#septic-throat-vocals)
- [Installing](#installing)
- [Using it in Logic Pro](#using-it-in-logic-pro)
- [Building from source](#building-from-source)
- [Making a signed installer](#making-a-signed-installer)
- [How it works](#how-it-works)
- [Quality and testing](#quality-and-testing)
- [Project layout](#project-layout)
- [Roadmap](#roadmap)
- [License](#license)

## The plugins

| | Septic Rig | Septic Throat |
|---|---|---|
| **For** | Guitar (and bass) | Vocals |
| **Signal path** | Gate, Rot pedal, three-channel amp, NAM captures, cabinet, EQ, delay, reverb | Filters, gate, compressor, de-esser, pitch voices, throat distortion, crusher, doubler, echo, reverb |
| **Formats** | AU, VST3, Standalone | AU, VST3, Standalone |
| **I/O** | Mono or stereo in, stereo out | Mono or stereo in, stereo out |
| **Factory presets** | 8 | 6 |

Both plugins share a preset system: factory presets show up in Logic's own preset menu, and
your own presets save from the plugin's header into
`~/Library/Application Support/Septic Suite/`.

## Septic Rig: guitar

```mermaid
flowchart LR
    IN([Guitar]) --> GATE[Gate]
    GATE --> ROT["Rot pedal<br/>Tight · Chainsaw · Filth · Capture<br/>+ Sub octave"]
    ROT --> AMP["Amp<br/>Sludge · Death · Crust · Capture"]
    AMP --> CAB["Cab<br/>4 built-in + any IR"]
    CAB --> EQ[5-band EQ]
    EQ --> DRIP[Drip delay]
    DRIP --> SEWER[Sewer reverb]
    SEWER --> OUT([Stereo out])
    subgraph "8x oversampled"
        ROT
        AMP
    end
```

### Built for low tunings

Drop B through drop F, 7- and 8-strings, baritones: low tunings turn to mud under high gain
unless the low end is handled before it reaches the distortion. The Rig gives you three places
to do that:

- **Tight** (Rot pedal section, 20–400 Hz) cuts lows *before* the amp, on every Rot mode
  including Off. 90–150 Hz keeps palm mutes percussive; 35–60 Hz leaves sludge its weight.
- The **Death channel** removes more lows between its own preamp stages, the way modern
  high-gain amps are voiced.
- After the amp, **Depth** sets the speaker-resonance thump, and the EQ's **Thump** and **Mud**
  bands sit exactly where a downtuned mix needs them.

The **gate** is keyed from the clean input and applied both before and after the amp, so it
shuts hard between staccato riffs without choking held notes.

### The Rot pedal

| Mode | What it is | Use it for |
|---|---|---|
| **Off** | Bypassed. Tight still applies. | Plenty of gain already |
| **Tight** | A screamer-style boost: clean signal plus a clipped high-passed copy, with a mid push | Modern death metal and slam: Drive low, Level high |
| **Chainsaw** | The Swedish death metal pedal with every knob maxed: a hard clipper into a huge low and 1.5 kHz double hump | Entombed and Dismember-style buzzsaw, best into the Crust channel at low amp gain |
| **Filth** | A starved fuzz whose bias collapses as you dig in, so it sputters and spits | Sludge, crust, d-beat |

**Sub** adds an analog-style octave divider under the riff, for funeral doom and a bass-less
band. It tracks best on single notes and power-chord roots.

### The amp

One high-gain structure (cascaded triode stages, tone stack, push-pull power amp with sag)
voiced three ways:

| Channel | Character | Stages |
|---|---|---|
| **Sludge** | Thick, loose and saggy, with a bias that blocks up on held chords: the fuzzy compression of a cranked bass-heavy stack | 4 |
| **Death** | Tight, articulate, enormous gain, lows trimmed between stages so palm mutes stay punchy at drop-A | 5 |
| **Crust** | Raw, ragged and mid-forward, less compressed: a dimed British amp with the edges left on | 3 |

| Control | Range | Notes |
|---|---|---|
| Gain | 0–10 | Preamp drive, about 44 dB of travel |
| Bass / Mid / Treble | 0–10 | Tone stack. Mid's centre follows the channel (500 Hz / 750 Hz / 1 kHz) |
| Presence | 0–10 | Upper-mid bite in the power amp |
| Depth | 0–10 | Low resonance in the power amp |
| Master | 0–10 | Power amp drive |
| Sag | 0–10 | How much the supply droops under load: bloom and compression |

### Cabinets

| Cab | Voicing |
|---|---|
| **4x12 Cesspool** | Modern closed-back with Vintage-30-style speakers: tight low end, aggressive 2.5 kHz presence |
| **4x12 Bog** | Vintage greenback-style: softer lows, a broad 1.4 kHz hump, darker top |
| **2x12 Gutter** | Open-back: lean lows and a honky 800 Hz voice that cuts in a crust mix |
| **1x15 Tar Pit** | A single 15: deep and round, rolls off early for doom and sludge |
| **User IR** | Any WAV or AIFF cabinet impulse response: from TONE3000 or a file (see below) |

**Mic** moves from off-axis (−, darker) to on-axis (+, brighter). **Low Cut** and **High Cut**
finish the job.

### Captures and TONE3000

![Septic Rig with captures loaded](docs/images/septic-rig-captures.png)

Besides its own three channels, the Rig plays **Neural Amp Modeler (NAM) captures**: neural
models of real amps and pedals, made by players who own the gear. There are three slots:

| Slot | Where | What goes in it |
|---|---|---|
| **Amp** | AMP → **CAPTURE** channel | An amp or full-rig (amp + cab) capture, `.nam` |
| **Rot pedal** | ROT → **CAPTURE** mode | A pedal capture in front of the amp, `.nam` (HM-2, Rat, boosts...) |
| **Cab** | CAB card | A cabinet impulse response, WAV or AIFF |

Each slot shows a card with the tone's picture, name, gear type, format and creator, and two
buttons: **TONE3000** and **FILE...**. **FILE...** loads a capture or IR already on your Mac.

**TONE3000, inside the plugin.** Click **FIND TONES ON TONE3000** in the header, or **TONE3000**
on any card. Sign in once (free account) and the browser stays signed in:

![TONE3000 search inside Septic Rig](docs/images/tone3000-search.png)

- **Style shortcuts** search straight for what this plugin is for: Death Metal, HM-2 / Swedish,
  Sludge & Doom, Doom, Crust & D-Beat, Grind, Black Metal, 5150 / 6505, Rectifier, Orange,
  Marshall and Bass. Or type anything: an amp, a pedal, a band.
- **Gear filters**: All, Amps & Rigs, Pedals, Cab IRs. Opening the browser from a slot sets the
  filter for you.
- **Your lists**: Favorites, Downloaded, Created, plus Trending and Latest.
- Click a tone to see its details and models; **LOAD INTO AMP / PEDAL / CAB** downloads the
  model you picked and switches that slot on. A full-rig capture turns the Rig's cab off, since
  it already has its own; an amp-only capture turns it on.
- **BROWSE TONE3000** opens the full TONE3000 catalog in your browser, with audio previews. Pick
  a tone there and it loads into the Rig by itself.

![A tone's page](docs/images/tone3000-tone.png)

With a capture in the amp, the amp's knobs change job: **Drive** pushes the capture,
**Bass / Mid / Treble / Presence** shape it afterwards, and **Level** sets its volume. Captures
are levelled to the same loudness on load, so switching between them doesn't jump in volume.
In ROT → CAPTURE, **Level** works as on the other modes and Tight and Sub still apply.

Downloaded models live in `~/Library/Application Support/Septic Suite/TONE3000/Loaded/`, and a
project remembers which tone and model it used. Open a project on another Mac and the card says
the file is missing: click it to download it again. Your TONE3000 sign-in is kept in the same
folder, readable only by your user account; **Sign out** in the browser removes it.

Tones on TONE3000 belong to their creators and carry their licences; the browser and the cards
always show who made each one. Powered by [TONE3000](https://www.tone3000.com).

### EQ, delay and reverb

- **EQ**: five bands chosen for low-tuned metal. *Thump* (85 Hz shelf), *Mud* (260 Hz),
  *Gut* (750 Hz), *Bite* (2.6 kHz) and *Fizz* (6 kHz shelf), each ±12 dB.
- **Drip**: a dark ping-pong tape echo. Repeats lose top and bottom and pick up grit as they
  fade, so long feedback doesn't clutter a downtuned mix.
- **Sewer**: a dark plate-style reverb with pre-delay. Its input is band-limited so the low end
  of a seven-string never washes into the tail.

### Factory presets

| Preset | Sound |
|---|---|
| **Morbid Dirge** | Old-school death metal: boosted Death channel, mids left in |
| **Stockholm Sewer** | The Swedish chainsaw: Chainsaw mode dimed into a crunchy Crust channel |
| **Swamp Crawl** | Sludge: Filth fuzz into a saggy Sludge channel through the 1x15 |
| **Slam Pit** | Brutal slam and tech death: very tight lows, hard gate |
| **D-Beat Plague** | Crust punk: raw, ragged, mid-forward |
| **Funeral Bell** | Funeral doom: sub octave, huge sag, long dark echoes |
| **Cavern Doom** | Cavernous death-doom: Sludge channel, sub octave, wet room |
| **Rotting Crunch** | Lower gain, for rhythm crunch and crust chords |

## Septic Throat: vocals

![Septic Throat](docs/images/septic-throat.png)

```mermaid
flowchart LR
    IN([Mic]) --> CLEAN[Low / high cut]
    CLEAN --> GATE[Gate]
    GATE --> CRUSH[Compressor]
    CRUSH --> DEESS[De-esser]
    DEESS --> VOICES["Voices<br/>Gut −12 · Demon −7 · Wraith +12"]
    VOICES --> FILTH["Fry distortion<br/>+ Crust crusher"]
    FILTH --> DOUBLE[Doubler]
    DOUBLE --> ECHO[Echo]
    ECHO --> CRYPT[Crypt reverb]
    CRYPT --> OUT([Stereo out])
```

| Section | Controls | What it does |
|---|---|---|
| **Throat** | Low Cut, High Cut | Clean-up, or a narrow band for megaphone and telephone tones |
| **Gate** | Threshold, Release | Kills breaths and room noise between phrases |
| **Crush** | Squash, De-ess | One-knob compressor (threshold, ratio and make-up move together) and a split-band de-esser |
| **Voices** | Gut, Demon, Wraith | Pitch-shifted copies blended under the voice: an octave down for gutturals, a fifth down for demonic harmony, an octave up for squeals and shrieks |
| **Filth** | Fry, Crust, Double | Throat distortion that emphasises the 1–4 kHz rasp, bit and sample-rate crushing, and a wide double-tracked spread |
| **Echo** | Time, Repeats, Mix | The same dark ping-pong echo as the Rig. Short times give a crust slapback |
| **Crypt** | Size, Pre-delay, Mix | Dark reverb with a band-limited send |

### Factory presets

| Preset | Sound |
|---|---|
| **Gutter Growl** | Death metal low growl: an octave-down shadow and grit under the voice |
| **Cavern Possession** | Two sub voices in a wet cave |
| **Pig Squeal** | Slam squeals: pitched up, shredded, gurgling |
| **Crust Shout** | D-beat vocals through a blown PA horn, slapback echo |
| **Sermon of Rot** | Doom chant: doubled wide, a fifth below, a long dark hall |
| **Dry Scream** | Compressed, raspy highs, de-essed hard |

## Installing

**From a release:** download `Septic-Suite-<version>.dmg` from the repository's
[Releases](../../releases), or from the latest run of the **Build** workflow under
[Actions](../../actions), then:

1. Open the `.dmg` and double-click **Install Septic Suite.pkg**.
2. Click **Customize** if you only want some formats. Logic Pro needs the **Audio Units**.
3. Open Logic Pro.

If macOS says it can't check the installer for malicious software (installers that aren't
notarized), right-click it and choose **Open**, then **Open** again.

To remove everything, double-click **Uninstall Septic Suite.command** in the same disk image.

**System requirements:** macOS 11 Big Sur or later, Apple silicon or Intel. Any AU or VST3 host.

## Using it in Logic Pro

1. Create an **audio track** with your interface's guitar or mic input. Mono is fine: both
   plugins turn mono into stereo.
2. In an **Audio FX** slot choose **Audio Units → Septic Audio → Septic Rig** (or **Septic
   Throat**).
3. Pick a preset from the plugin's header, or from Logic's preset menu at the top of the plugin
   window.
4. To play through it live, enable the track's **input monitoring** and set **Logic Pro →
   Settings → Audio → I/O Buffer Size** to 64 or 128 samples.

**Gain staging.** Septic Rig expects a guitar DI peaking around −12 to −6 dBFS. Set your
interface so the plugin's **IN** meter peaks in that range, and use **Input** to trim. The
plugins add almost no latency (a few samples for oversampling) and report it to Logic, so
recorded parts line up.

**Recording tip.** Record the clean DI and put Septic Rig on the track. You can change the
tone after the take.

## Building from source

**Requirements:** macOS 11 or later, Xcode 15 or later (or its Command Line Tools), and CMake
3.22 or later (`brew install cmake`). JUCE 8, NeuralAmpModelerCore and Eigen are downloaded automatically the first time you
configure.

```bash
git clone https://github.com/lepromatous/septic-suite.git
cd septic-suite
./scripts/build-macos.sh
```

This builds universal (Apple silicon and Intel) AU, VST3 and standalone versions of both
plugins, runs the test suite, and copies the plugins into `~/Library/Audio/Plug-Ins`, where
Logic finds them after a restart.

To work in Xcode instead:

```bash
cmake -S . -B build-xcode -G Xcode
open build-xcode/SEPTIC_SUITE.xcodeproj
```

The same project builds on Linux (VST3 and standalone; this is what CI uses) and should build on
Windows. The test suite runs anywhere it builds:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target SepticTests
build/SepticTests_artefacts/Release/SepticTests --check
```

## Making a signed installer

`./scripts/make-installer.sh` builds everything and produces `dist/Septic-Suite-<version>.dmg`:
an installer package (Audio Units, VST3 and the standalone apps, each optional) plus a read-me
and an uninstaller.

It signs and notarizes automatically when your Apple Developer credentials are on the Mac. Set
them up once:

1. **Certificates.** In Xcode, open **Settings → Accounts**, select your team, and click
   **Manage Certificates…**. Add a **Developer ID Application** and a **Developer ID
   Installer** certificate.
2. **Notarization.** Create an app-specific password at
   [account.apple.com](https://account.apple.com) (Sign-In and Security → App-Specific
   Passwords), then store it:

   ```bash
   xcrun notarytool store-credentials septic-notary \
       --apple-id you@example.com --team-id YOURTEAMID --password xxxx-xxxx-xxxx-xxxx
   ```

3. Run `./scripts/make-installer.sh`. It finds the certificates by name and uses the
   `septic-notary` profile. Override either with `SEPTIC_SIGN_APP`, `SEPTIC_SIGN_INSTALLER` or
   `SEPTIC_NOTARY_PROFILE`.

A signed and notarized `.dmg` installs on any Mac with no warnings. Without credentials the
script still produces a working, unsigned installer.

**GitHub Actions** builds an unsigned `.dmg` when you run the **Build** workflow by hand, and
attaches one to a GitHub Release when you push a version tag:

```bash
git tag v1.1.0 && git push origin v1.1.0
```

## How it works

**Oversampling.** Everything nonlinear in the Rig (the sub octave, the Rot pedal, every preamp
stage and the power amp) runs at 8x the host sample rate behind polyphase half-band filters.
At extreme gain, aliasing is what turns a high-gain tone harsh and fizzy. The vocal
distortion runs at 2x.

**The amp.** Each preamp stage is a coupling high-pass, gain, an asymmetric triode transfer
curve and a Miller-capacitance low-pass. Grid conduction clips the positive swing early while
the negative swing runs on toward cutoff, and every stage inverts, so even and odd harmonics
build up the way they do in a tube preamp. Each stage tracks its own grid-current envelope and
shifts its bias: that gives held chords their bloom, and in the Sludge channel the farty
blocking distortion. The tone stack sits between preamp and power amp. Presence and depth act
inside the power amp, before it clips, as negative feedback would. A supply-sag envelope pulls
the power-amp drive down under load.

**Captures** run through [NeuralAmpModelerCore](https://github.com/sdatkinson/NeuralAmpModelerCore),
the reference NAM engine. Captures are trained at 48 kHz; at any other host rate the Rig
resamples into and out of the model (Lagrange interpolation, 1 ms of reported latency) so the
capture sounds the same at 44.1 or 96 kHz. Pedal captures run before the oversampled section,
amp captures after it, at the rate they were trained at, since the model already contains the
amp's own aliasing behaviour. Models load on a background thread and are swapped in without
stopping audio.

**Cabinets** are cascades of filters fitted to close-miked cabinet responses: the low
resonance, the cone's upper-mid peaks and notches, and the steep fall above 5 kHz. User IRs run
through zero-latency partitioned convolution.

**Voices** in Septic Throat use a two-head granular pitch shifter with raised-cosine
crossfades. On a voice an octave down it drags the formants low with the pitch, which is what
makes a guttural sound like it came out of a pit rather than a cartoon.

**Real-time safety.** No allocation, locks or file access on the audio thread. Parameters are
read through pre-resolved atomics. Gains and mixes are smoothed per sample. Filters run in
double precision.

## Quality and testing

`Tests/TestMain.cpp` drives the real plugin processors offline on synthetic material: a drop-A
guitar DI (Karplus-Strong strings: galloping palm mutes, an open chord, tremolo picking, then
silence) and a growled vocal. `SepticTests --check` runs these checks, and CI runs them on
every push:

| Check | Result |
|---|---|
| Every factory preset produces finite output | pass |
| Peaks never exceed full scale, with presets, random automation or noise input | max 1.000 |
| Riff level across Rig presets | −12 to −16 dBFS RMS |
| Gate silence after the riff (defaults) | below −200 dBFS |
| Inharmonic energy (aliasing) at full gain on a 2.6 kHz sine, with cab | −43 dB |
| Gut voice pitch: 220 Hz in | 111 Hz out |
| Random automation, block sizes 1–1024, 44.1–192 kHz | stable |
| Save and restore of every parameter | identical |
| CPU, one core of a cloud Linux VM | Rig 7–11x real time, Throat about 50x |
| NAM captures (standard WaveNet, LSTM) at 44.1, 48 and 96 kHz | load, play, keep pitch |
| Capture channel and pedal slot, with session save and restore | pass |
| TONE3000 sign-in (PKCE, browser redirect), API parsing and query building | pass |

`SepticTests --render <folder>` writes every factory preset to WAV for listening, and
`--screenshots <folder>` renders both interfaces and the TONE3000 browser to PNG.

![Measured spectra](docs/images/rig-spectra.png)

For a full plugin-format conformance check, run [pluginval](https://github.com/Tracktion/pluginval)
on the built AU or VST3 at strictness level 5 or higher.

## Project layout

```
Source/
  DSP/          Plain C++ signal processing: filters, gate, Rot pedal, amp, cabinets,
                EQ, delay, pitch shifter, compressor, de-esser, distortion, crusher, doubler
  Rig/          Septic Rig processor (parameters, presets, signal path), editor and
                the TONE3000 browser
  Capture/      NAM capture slots: loading, resampling, loudness levelling
  Tone3000/     TONE3000 API client, sign-in and browser redirect receiver
  Throat/       Septic Throat processor and editor
  Common/       Shared look and feel, widgets, parameter helpers, preset manager
Tests/          Offline test runner: checks, renders and screenshots
installer/      Installer layout, welcome and finish pages, post-install hook, uninstaller
scripts/        build-macos.sh and make-installer.sh
docs/images/    Screenshots and measurements
```

## Roadmap

- A second user-IR slot with blend and phase alignment
- Tuner and tap tempo
- Septic Rig bass voicing with a clean/dirty crossover
- Formant control independent of pitch for the Throat voices

## License

Private software for personal and household use. See [LICENSE](LICENSE). Built with
[JUCE](https://juce.com), [NeuralAmpModelerCore](https://github.com/sdatkinson/NeuralAmpModelerCore)
(MIT) and [Eigen](https://eigen.tuxfamily.org) (MPL 2.0). TONE3000 and its logos belong to
TONE3000 and are used as its integration guidelines ask. The in-plugin search is built for this
private, household build; contact support@tone3000.com before distributing Septic Rig any
wider. Equipment names are used only to describe a sound; Septic Suite is
not affiliated with their owners.
