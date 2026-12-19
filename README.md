# BA Mix Scope 2.1 for Intel Macs

A meter for comparing your buses with the instruments in recorded music. At 0 dB trim it passes audio unchanged. The optional Bus trim controls change gain at your instrument inserts. EQ is always manual.

![Mix bus after a 20 second test signal](docs/mix-bus.png)

**Updating from 2.0?** Install the package and open your project normally. The AU still appears as **BA Mix Scope 2**. Version 2.1 updates that plugin and BA Reference Manager 2 in place. It keeps the original **BA Mix Scope** separate so older projects can keep using that version. Only instances of the same plugin generation can link.

**Keep your presets.** Open saved songs or blends in **My references**. Version 2.1 automatically checks existing Reference Manager measurements, including compatible older profiles, without rewriting your presets. On an instrument, hover over the graph to see the adjustment. Use **More → Calibrate instrument targets on this instance** to compare with the original. New imports use the same checks.

**The green line is the average in dB.** Each distinct usable song counts once. The shading shows typical variation. The new checks make EQ advice more conservative in bands where separation is unreliable. Full-mix audio and manual targets get no separation correction. For examples and limits, see [calibration and results](docs/calibration.md).

## Start with one song

1. Quit Logic, unzip the [BA-Mix-Scope-2-Intel download](https://github.com/52chick52/BA-Mix-Scope/actions/runs/50486887269/artifacts/17309601273) and open **BA Mix Scope 2.pkg**. The package is unsigned. If macOS blocks it, use Privacy & Security → Open Anyway only if you trust this build.
2. Open a copy of your project. On **Stereo Out**, insert **Audio Units → Bad Actress → BA Mix Scope 2** and select **Mix bus**. Leave this window open during preparation.
3. Choose **Songs…** for a local MP3, WAV, AIFF or FLAC. You can select several songs together. **Folder** includes supported files in subfolders too. Use recordings you have permission to analyse. Protected streaming tracks are unsupported.
4. Wait for the loaded count. The first run downloads the local separation engine and four specialist models (about 321 MiB for the weights, plus the runtime). This takes four passes. Allow extra time on Intel Macs. It runs outside the audio callback, but uses CPU, so prepare your references before mixing. Audio stays on your Mac. Unchanged files reuse cached measurements.
5. On your drum group, insert BA Mix Scope 2 **after** your usual EQ and choose **Drums**. The green curve now represents the estimated drum part of the reference. Press **Measure** and play a comparable passage. Amber shows your live drums. A positive number below a frequency means the measured drums have more energy in that band than the target after level matching. Make small moves in your own EQ and watch the amber line respond.
6. Repeat for **Bass**, **Guitars / other** and **Vocals**. You only load the song once. Demucs groups guitars, keys and other accompaniment together. Separation is an estimate, especially with dense or heavily mastered records.

## Measure Stereo Out

1. Place **BA Mix Scope 2** after the EQ you are adjusting on Stereo Out. Choose **Mix bus**, load a song or blend, and press **Measure**. Play 20 seconds of a comparable section with the window open. No instrument links are needed for this reading.
2. The **Mix EQ** panel shows up to three proposed bell filters using frequency, gain and Q. It compares against the original full mix. The separate Balance table below needs linked instrument groups.
3. Try one move in your own EQ and click **Measure again** on the same passage. Adjusting other buses will also change Stereo Out. Finish those first. Hover over a **?** for help.

## Read agreement

![Drum target with a hovered frequency](docs/drums.png)

The screenshots show generated test data in a local JUCE host. The marks under the graph compare whole-song tonal shapes for the selected role, independent of the **Extra range** setting.

| Mark | Meaning |
| --- | --- |
| Teal | At least 75% of usable targets are within 2 dB of the average in this band. |
| Amber | More variation. No automatic suggestion will be centred here. Nearby filters can still affect it. |
| Grey | Fewer than two targets. You can compare with one song, but there is no agreement estimate. |

Hover to see the exact frequency under the cursor and the agreement count at the nearest measured band. **Agreement measures similarity between targets.** It cannot guarantee that a separated instrument is correct. Adding your own measurement under More gives it a vote too. During audio import, identical full-mix curves count once.

**Demucs FT** indicates the four specialists of HTDemucs fine-tuned for drums, bass, other and vocals. When unavailable the helper can use standard HTDemucs and report the fallback. Standard and older profiles show **Standard / legacy**. Separation happens offline on the Mac. New profiles flag stems over 18 dB below the complete song as weak. Those stems are excluded from that role’s targets. Balance uses songs with usable levels for all participating buses. This precaution can exclude intentionally quiet instruments. Overlapping parts can still be confused. Do not use the reported levels as a reconstruction of the original faders.

## Capture playback outside Logic

1. Open **Applications → BA Reference Manager 2** on macOS 13 or later. Leave Logic closed if you like. Use only playback you have permission to record. Protected services may provide silence. This feature does not download songs or bypass restrictions.
2. **All system audio** can be included. Silence other apps, calls and notifications before recording. The manager requests only an audio output from ScreenCaptureKit. It does not record microphone input or save screen images.
3. Enter a song or playlist name. For a single song, untick **Auto blend**. For a playlist, tick it and choose **Safari** or **Chrome**. Keep YouTube Music open in that browser’s selected tab in its front window. Turn off autoplay beyond the playlist and crossfade. Allow macOS Automation access if prompted. The manager checks the active tab URL locally for changes of YouTube video ID. **YouTube linked** means a track ID is available. A change can split songs even without silence. **Gaps only** uses two seconds of quiet instead.
4. Click **Capture System Audio**. On Sequoia, grant BA Reference Manager 2 access in **System Settings → Privacy & Security → Screen & System Audio Recording** if prompted. Reopen the app if macOS requests it, then start capture again.
5. Once **RECORDING** appears, play your audio and check the level. If it stays quiet, check playback and permission. Some sources cannot be captured. Use **Discard** to cancel. Keep the manager window open and the Mac awake. Minimise it if needed.
6. Click **Stop & Analyse** or let playback end. With continuous audio packets, 30 seconds of silence after a usable track ends the session. Initial silence or missing packets time out after about a minute. The helper separates tracks in the background after recording stops. Keep the manager running until analysis finishes. First use needs internet access for the separation engine.
7. Open **My references** in Mix Scope. Look for **Blend -** followed by your capture name. Individual segments are saved too. If you captured an ad or another sound, select the good tracks and click **Save blend** to make a cleaner set.

Silence detection is approximate. Audio below −55 dBFS counts as quiet. In Gaps only mode, long musical pauses can split a song and gapless tracks can merge. Each segment needs five seconds of audible material. Continuous music is capped at ten minutes per segment. In single-song mode this ends the recording. Playlist mode starts another segment, with a two-hour session limit. Allow about 1 GB of temporary storage per hour.

Temporary recordings are local stereo 48 kHz WAVs. The manager removes them after analysis, failure or discard. Closing the recording window discards the session. After an unexpected quit, reopen the app to allow cleanup of the previous temporary folder. The reference library and measurement cache retain analysis data.

## Build a catalogue outside Logic

Open **BA Reference Manager 2** in Applications. You can also launch it from **My references** in the AU.

- **YouTube Music** opens your browser. Copy individual song links, then click **Paste song links**. You can paste multiple links together or use **Playlist CSV** with a Google Takeout playlist export containing video IDs. A playlist URL alone cannot supply the track list. Titles are requested from YouTube using the video IDs. If metadata is unavailable, you will see the ID. No account credentials are needed.
- **Needs audio** stores your shortlist. Links contain no audio or measurements. Use **Attach audio** with the matching recording where permitted. A link alone cannot build a target. You can also capture permitted playback separately. Captures use the name you enter and are not automatically matched to links.
- **Add audio or folder** measures a batch in the background. Leave the app open. **Import profiles** reuses complete Mix Scope JSON libraries with all five roles and level data. The AU's **More → Load library** still supports partial sets.
- Under **Ready in Mix Scope**, select the songs, give the collection a name and click **Save blend**. The selection can include earlier blends. Identical full-mix curves count once. Saving a blend creates a snapshot.
- In Logic choose **My references** to find the songs and blends. The list refreshes each time you open it. Choose a target to share with the current buses. Adding music to the catalogue leaves the active mix unchanged until you choose it.
- **Show library** reveals the JSON measurements in Finder under ~/Library/Application Support/BA Mix Scope/References. If Logic cannot see that directory automatically, use **More → Load library** to select a file manually. The manager stores references locally and does not store copies of the audio.

## Flat target

With a target selected, tick **Flat target**. The reference average at each frequency becomes zero. The shading includes variation within new recordings and the Extra range allowance. Older profiles only have whole-song targets. Amber is live and blue is the held measurement. Lines above zero show relatively more energy than the target and lines below show less. The display clips at ±12 dB. The switch affects only the view.

## Blends and EQ guidance

Each import replaces the shared selection. Select the whole set at once. Each distinct usable song has one vote per band. The centre is the arithmetic mean of the level-matched curves in dB. Within a song louder passages carry more weight. The shading includes the 10th to 90th percentile of level-matched tonal shapes across overlapping eight-second passages, excluding near silence. Across songs it uses the lower quartile of low edges and upper quartile of high edges plus Extra range. A quieter verse widens the range if its tonal balance differs. A simple volume change leaves the shape alone. The 14 numbers on an instrument instance show the completed 20-second average minus the reference average, in dB. A positive EQ suggestion means boost, a negative one means cut. These are starting points for a bell filter in your EQ.

The EQ calculation estimates the combined response of up to three bell filters and selects moves predicted to reduce error outside the target range. Each move is limited to ±2 dB for Mix EQ or ±4 dB for Bus EQ. The centre frequency must also be within 35 dB of the strongest measured band in both the reference and the bus. Apply moves on one bus at a time and remeasure before adjusting Stereo Out. Otherwise you can correct the same issue twice. A 14-band tonal match cannot assess performance, reverb or perceived quality. Compare at matched listening levels and keep only changes that improve the song.

## Get a reliable drum reading

| Colour | With Drums selected |
| --- | --- |
| Green | Target from the estimated drum stem of each reference. Mix bus uses the full song. |
| Orange | Your drum bus right now. Untick **Live** to hide this moving curve. |
| Blue | Your measured drum bus, held after 20 seconds of active audio. |

1. Put your EQ before BA Mix Scope on the drum bus. Pick **Drums** and check that the Agreement row shows at least one usable target.
2. Loop a representative chorus. Click **Measure** below the graph and keep this window open while the music plays. The bar tracks analysed audio, so silence or slow screen updates can lengthen the wait. **Restart** discards a partial pass.
3. At **Complete / EQ held**, compare blue with green. The 14 numbers and EQ suggestions stay fixed during playback. For example, +3 dB under 100 Hz means your average is 3 dB above the target there. A suggested EQ gain of −2 dB means try cutting 2 dB. Differences and suggested moves can differ because the shaded range allows variation and EQ bands interact.
4. Make one or two small adjustments in your EQ. The orange line follows what you do. Hover over it for frequency. Click **Measure again** and replay the same passage. Changing the reference or tolerance can recalculate the suggestions against the same measured audio. Changing the instrument role, sample rate or restoring project state clears the reading.

**More → Save library** stores all five sets of targets as JSON. **More → Load library** opens these measurements without reprocessing songs. Bus trims stay with the instrument instance in your project and are excluded from reference libraries. **More → Add 20 s average as a target** adds the completed blue curve to your references for that role. Leave this alone when comparing with a commercial reference. **More → Clear targets for this role** clears that role across linked instances.

## Read the mix-bus panel

Play at least two linked instrument groups together with a separated reference loaded. The mix-bus table compares each active group's RMS level to the mean level in dB of the active groups. Each song uses the same group selection before blending. This removes differences in overall volume between songs. Changing Stereo Out gain does not enter this calculation. If a group drops out, the comparison set can change. Compare similar sections with the same instruments playing.

For example, if drums are 6 dB louder than bass in your track but just 2 dB louder in the reference, the two rows read drums 2 dB high and bass 2 dB low. You could trim drums down 2 dB and raise bass 2 dB. Recheck after a few seconds. Treat these as guides, especially for very quiet stems.

### Use the built-in faders

Insert one scope last on each group and select its role. Leave **On post-fader aux** off for a normal insert. For a new mix, leave group faders at 0 dB. In an existing mix keep track of any fader offsets or automation before changing routing. If you already use a Gain plugin before the scope, its gain is included in the reading. There is no need to remove it.

Use **Bus trim** on the Mix bus instance. This applies real gain at the matching instrument insert, from −12 to +6 dB with a 25 ms ramp. It works with the instrument window closed. Double-click to return to 0 dB. Watch headroom on positive trims. Changing roles or switching to a post-fader monitor resets the trim. Use one Mix bus and one normal insert per role. Duplicate mix controllers or duplicate instrument inserts disable remote adjustment. Logic's own channel faders and automation remain untouched.

- **Pre-fader** is the normal insert reading. It tracks EQ before the meter. Moving the group fader changes Stereo Out but does not directly change this insert's input.
- **Post-fader** is for measuring actual fader moves. Create a post-fader send at 0 dB on the group to an unused bus. Put the meter on its receiving aux, select the matching role and tick **On post-fader aux**. Set that aux to **No Output** to avoid doubling the mix. Leave the original output unchanged. Confirm the aux receives audio. Ticking the box alone cannot change Logic's routing. This return takes priority over a regular insert of the same role.
- **No link** means the role isn't connected. **Multiple** means more than one instance is reporting the same role at the same priority. Use one per group.

Use one active project and mix-bus instance at a time. Sharing is process-wide. Separate host processes cannot exchange meters. Use the library commands under More to transfer targets manually if needed. If Logic blocks the helper, open **Applications → BA Mix Scope 2 → Prepare References.command**, choose songs, save JSON and choose **More → Load library** in the plugin.

## Verification

The SHA-256 checksum of the unpacked 2.1.0 installer from this build is `64348aefdaf45b5ea676cd6c21409db7fd0d5a59d4a0e31e8e08ed2e459b7997`.

The Intel macOS workflow compiles the AU, checks a mixed-generation Manager blend and a saved 2.0 processor state, verifies the installer manifest and new AU identity, checks the architecture and ad hoc signature, installs the package, runs Apple's auval and tests 500 stereo blocks at 48 kHz. It checks Core Media conversion and stereo WAV readback with generated samples, plus the playlist split and silence timeout. It also tests local separation on generated audio including MP3 folder import. See the [macOS build log](https://github.com/52chick52/BA-Mix-Scope/actions/runs/50486887269) for results. The workflow does not record live system playback, run Logic, exercise Finder dialogs or benchmark CPU on a 2018 MacBook Pro. JUCE and the optional separation tools have their own licences.

## Reading the new comparisons

Only references missing the width or peak data need reanalysis for these two comparisons. After Measure finishes, **Stereo width** shows the percentage of energy in the stereo difference signal. Mono reads zero. Check a wide mix in mono before adding width. **Peak / RMS** averages how far peaks rise above the average level in short windows, weighted by energy. Higher readings can reflect stronger drum hits, sparser playing or less limiting. They cannot reveal a compressor setting. Compare similar parts of songs and audition small changes.

The automated EQ test applies known bell boosts and cuts to generated tones and checks whether the suggestions bring them closer to the original. The separation test checks that the expected outputs are produced. Neither establishes the accuracy of individual instrument levels in commercial music. Guitar targets include other accompaniment. Treat small differences as listening prompts.

### Repeatable tests

- [2.1 calibration results](docs/calibration.md) include frequency-level measurements, EQ tests and limitations. The [2.0 separation check](docs/accuracy.md) describes the earlier ten-song study.
- The editor test under `tests` generates the example screenshots. It runs the actual processor with simulated stereo playback at 44.1, 48 and 96 kHz. It exercises the Measure controls, EQ limits, agreement, queue, silence, recall, invalid imports, weak sources and duplicate trims. To build it separately with JUCE 8.0.6, configure the `tests` folder in CMake with `JUCE_ROOT` pointing to the JUCE source directory. Build and run the ScopeTest target. This is optional developer tooling.
