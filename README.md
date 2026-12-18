# BA Mix Scope 0.4.0 for Intel Macs

A meter for comparing your buses with the instruments in recorded music. It never applies EQ, changes gain or moves a fader.

## Start with one song

1. Quit Logic, unzip the [successful build's BA-Mix-Scope-Intel artifact](https://github.com/52chick52/BA-Mix-Scope/actions/runs/50286439211) and open **BA Mix Scope.pkg**. The package is unsigned. If macOS blocks it, use Privacy & Security → Open Anyway only if you trust this build.
2. Open a copy of your project. On **Stereo Out**, insert **Audio Units → Bad Actress → BA Mix Scope** and select **Mix bus**. Leave this window open during preparation.
3. Choose **Songs…** for a local MP3, WAV, AIFF or FLAC. You can select several songs together. **Folder** includes supported files in subfolders too. Use recordings you have permission to analyse. Protected streaming tracks are unsupported.
4. Wait for the loaded count. The first run downloads the local separation engine and model. Separation can take several minutes per song. It runs outside the audio callback, but uses CPU, so prepare your references before mixing. Audio stays on your Mac. Unchanged files reuse cached measurements.
5. On your drum group, insert BA Mix Scope **after** your usual EQ and choose **Drums**. The green curve now represents the estimated drum part of the reference. Play a comparable passage. Amber shows your drums. A positive number below a frequency means your bus has more energy there relative to its own tonal balance. Make small moves in your own EQ and watch the amber line respond.
6. Repeat for **Bass**, **Guitars / other** and **Vocals**. You only load the song once. Demucs groups guitars, keys and other accompaniment together. Separation is an estimate, especially with dense or heavily mastered records.

## Blends and EQ guidance

Each import replaces the shared selection. Select the whole set at once. Each song has one vote per band. The centre is the median, halfway between two targets for a two-song blend. The shaded area covers the middle 50% plus the Extra range setting on each side. The 14 numbers on an instrument instance show the tonal difference in dB. A positive EQ suggestion means boost, a negative one means cut. These are starting points for a bell filter in your EQ. The line responds faster than the advice, which uses roughly eight seconds of smoothing and refreshes about every three seconds of analysed audio. **Reset avg** starts over for a different passage.

**Save library** stores all five sets of targets as JSON. **Load library** opens these measurements without reprocessing songs. Old 0.3.1 saved libraries may lack the full mix level. Reimport the original songs for level comparisons. **Capture reference** adds a tonal curve for the selected role only. **Clear role** clears that role across linked instances.

## Read the mix-bus panel

Each row shows the instrument's RMS level relative to Stereo Out, the same ratio in the references, and how far above or below that target you are. For example, a bus at −8 dB against a −10 dB reference reads 2 dB high. Treat this as a guide. Master processing, arrangement, pan, sends and the part of the song you play all affect the comparison. Stereo Out alone cannot identify the separate buses in your live session.

- **Pre-fader** is the normal insert reading. It tracks EQ before the meter. Moving the group fader changes Stereo Out but does not directly change this insert's input.
- **Post-fader** is for measuring actual fader moves. Create a post-fader send at 0 dB on the group to an unused bus. Put the meter on its receiving aux, select the matching role and tick **On post-fader aux**. Set that aux to **No Output** to avoid doubling the mix. Leave the original output unchanged. Confirm the aux receives audio. Ticking the box alone cannot change Logic's routing. This return takes priority over a regular insert of the same role.
- **No link** means the role isn't connected. **Multiple** means more than one instance is reporting the same role at the same priority. Use one per group.

Use one active project and mix-bus instance at a time. Sharing is process-wide. Separate host processes cannot exchange meters. Use Save library and Load library to transfer targets manually if needed. If Logic blocks the helper, open **Applications → BA Mix Scope → Prepare References.command**, choose songs, save JSON and choose **Load library** in the plugin.

## Verification

The Intel macOS workflow compiles the AU, checks the architecture and ad hoc signature, installs the package, runs Apple's auval and tests 500 stereo blocks at 48 kHz. It also tests local separation on generated audio including MP3 folder import. See the linked run for results. The workflow does not run Logic, exercise Finder dialogs or benchmark CPU on a 2018 MacBook Pro. JUCE and the optional separation tools have their own licences.
