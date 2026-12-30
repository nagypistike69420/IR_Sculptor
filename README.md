# Cabinet IR Sculptor (JUCE 8 VST3)

A native Windows x64 VST3 cabinet impulse response blender and minimum-phase loader by **stab**.

## Project Layout

- `CMakeLists.txt` — Fetches JUCE `8.0.4`, builds VST3 only, C++20, warnings-as-errors disabled.
- `Source/IrEngine.h` / `Source/IrEngine.cpp` — 4 IR slots, blend weights, frequency-domain auto-normalization, 20 Hz–20 kHz log curve helpers (`-80 dB` floor, `24 dB` span), real-cepstrum minimum-phase FFT reconstruction, lock-free double-buffered IR swap.
- `Source/PluginProcessor.h` / `Source/PluginProcessor.cpp` — JUCE `AudioProcessor` wrapper around `IrEngine` using `juce::dsp::Convolution`, parameter smoothing, click-free dry/wet bypass, latency reporting, denormal protection, and zero allocations/locks/rebuilds inside `processBlock()`.
- `Source/PluginEditor.h` / `Source/PluginEditor.cpp` — Minimal v1 native UI with 4 drag-and-drop IR slot cards, gain sliders, phase/solo/mute toggles, Min-Phase toggle, Trim, and Bypass.
- `.github/workflows/build-vst3.yml` — Automated Windows x64 Release VST3 build via GitHub Actions.

## Build Windows x64 `.vst3` on GitHub Actions

1. Unzip this project and push its contents to a new GitHub repository (make sure the hidden `.github/workflows/build-vst3.yml` file is included).
2. Open the **Actions** tab on GitHub, select **Build VST3**, and wait for the run to complete (or trigger it manually with **Run workflow**).
3. Download the artifact **`Cabinet-IR-Sculptor-Windows-x64-VST3`**.
4. Unzip it and copy the `Cabinet IR Sculptor.vst3` folder into:
   `C:\Program Files\Common Files\VST3\`
5. Rescan plugins in your DAW.

## Build Locally (Windows)

```powershell
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target CabinetIRSculptor_VST3 --parallel
```

The built plugin bundle will be located at:
`build\CabinetIRSculptor_artefacts\Release\VST3\Cabinet IR Sculptor.vst3`
