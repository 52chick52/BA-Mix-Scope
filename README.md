# BA Mix Scope • Intel Mac evaluation build

[Download from GitHub Actions](https://github.com/52chick52/BA-Mix-Scope/actions/workflows/build.yml). Sign in, open a successful 0.3 build and download **BA-Mix-Scope-Intel** under Artifacts. Unzip, quit Logic and open **BA Mix Scope.pkg**. The installer is unsigned and the AU is ad hoc signed. macOS may block installation. Only if you trust this build, use System Settings → Privacy & Security → Open Anyway. No need to disable Gatekeeper.

Open a copy of a Logic project. Look under Audio FX → Audio Units → Bad Actress → BA Mix Scope. If missing, check Logic Pro → Settings → Plug-in Manager and rescan the component. The installer places the component in /Library/Audio/Plug-Ins/Components and the optional reference utility in /Applications/BA Mix Scope.

## Compare songs

1. Before mixing, open **Applications → BA Mix Scope → Prepare References.command**. A Terminal window opens. Leave it open. The first run needs internet and disk space for Python, PyTorch, Demucs and its model. Analysis runs locally on CPU and can take longer than playback. No song uploads. Use files you have permission to analyse.
2. Select one or more local WAV, AIFF, FLAC or MP3 files together. Choose a new JSON filename. Wait for Finder to reveal the finished library. Protected streaming tracks are unsupported. The utility stores measurements only. Demucs estimates drums, bass, vocals and everything else together. Keyboards and guitars can share the Other stem.
3. Insert BA Mix Scope after the EQ you want to assess. Choose the matching role, then **Import targets** and select your JSON. Use the same file on each bus. Each song has equal weight. The centre line is the median per band. Green covers the middle 50% plus the Extra range allowance on each side. Amber is the live signal, normalised for tonal comparison. Allow a few seconds for changes to settle.
4. Try the suggested bell frequency, gain and Q in your own EQ by ear. These are approximate starting points based on 14 bands. Nearby suggestions can overlap. The plugin never moves a control for you.
5. To add a tonal target from playback, reset the average, play a representative passage and choose **Capture reference**. **Save library** exports all roles for another project. Captures add spectral shapes only. Use separated songs for fader guidance. Loading a saved library replaces the previous library.

## Measure real fader changes

A standard Logic insert is upstream of the fader. To include fader moves, create one dedicated aux per instrument group.

- On the instrument group, make a post-fader send at 0 dB to an unused bus. Set the receiving aux to **No Output** to avoid doubling the mix. Leave its input clean.
- Insert BA Mix Scope on that aux, choose its role and enable **Link post-fader return**. Repeat for at least two roles. Use one linked return per role. Keep the original group outputs unchanged.
- On Stereo Out, insert another instance, choose Master and import the prepared library. Play the groups together. Adjust the original group faders. The linked meters remain active with their windows closed.

The master compares recent RMS levels against median stem levels, removes the common gain difference and limits each suggestion to ±6 dB. Compare similar musical sections. Silence, arrangements, pan and separation leakage can skew the recommendations. Linking requires the same hosting process. Avoid multiple active projects. If Logic suspends an aux with No Output, route it to an unused hardware output with nothing connected. If links are missing, check routing and hosting before relying on any suggestions.

## Verification and limits

Target is Intel x86_64 AUv2. The workflow builds JUCE 8.0.6 on macOS, verifies architecture and signature, installs the package, runs auval and compares 500 stereo blocks at 48 kHz with the editor closed. See the specific run for results. Logic Pro 11.2, sustained CPU usage and the complete Mac importer experience still require hands-on testing. No subscription or Python runtime is needed to mix with saved targets. JUCE and the optional tools have their own licences.
