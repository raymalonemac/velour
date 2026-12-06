# Velour — lookahead resonance balm (VST3 / AU / Standalone)

It finds harsh resonances in your audio and turns them down automatically, a bit like Tamer or soothe.
The detector reads up to 20 ms of audio before the playhead, so the cut is already in place when a harsh transient plays.

## Controls
| Knob | What it does |
|---|---|
| LO / HI LIMIT | Sets the band that gets processed. You can also drag the teal and violet handles in the display, and double-click a handle to reset it |
| ATTACK / RELEASE | How fast the reduction clamps down / lets go |
| SPREAD | Width of the reference envelope: low is surgical, high is broad and smooth |
| FOCUS | Selectivity: low catches anything above the envelope, high catches only sharp peaks |
| AMOUNT | How much of each resonance is removed (up to 24 dB) |
| LOOKAHEAD | How far ahead of the playhead the detector looks (0–20 ms). Latency doesn't change when you move it |
| MIX / OUTPUT | Dry/wet balance and output gain |
| DELTA | Lets you listen to only what is being removed |
| BYPASS | Bypasses the effect. Latency is kept, so tracks stay aligned |

8 presets: Default, Vocal De-Harsh, Gentle Master, Cymbal Balm, Guitar Fizz, Synth Lead, Boxy Low-Mids, Transient Catcher.
Latency is about 43 ms at 44.1, 48 or 96 kHz, and it's reported to the host for delay compensation.

## Build locally (macOS, needs Xcode + CMake)
```bash
cd Velour
cmake -B build -G Xcode -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build --config Release --target Velour_VST3 Velour_AU Velour_Standalone
```
The build copies the plugins into `~/Library/Audio/Plug-Ins/VST3` and `~/Library/Audio/Plug-Ins/Components`.
Run the DSP tests:
```bash
cmake --build build --config Release --target velour_tests && ./build/Release/velour_tests
```

## Install (no build needed)
- **macOS:** [Velour-macOS.pkg](https://github.com/raymalonemac/Velour/releases/latest/download/Velour-macOS.pkg) installs the AU and VST3 for Apple Silicon and Intel. The installer isn't signed, so the first time macOS blocks it: open System Settings > Privacy & Security, click **Open Anyway**, then run it again.
- **Windows:** [Velour-Windows-Setup.exe](https://github.com/raymalonemac/Velour/releases/latest/download/Velour-Windows-Setup.exe) installs the 64-bit VST3 to `C:\Program Files\Common Files\VST3`. If SmartScreen appears, click **More info > Run anyway**.

Then rescan plugins in your DAW.

## Releases
Every push to `main` builds both installers on GitHub Actions and publishes them as a new release marked "latest".
