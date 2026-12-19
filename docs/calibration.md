# How Mix Scope 2.1 checks a reference

## What changes when you open an old song?

**Open it normally in My references.** The plugin reads the measurements saved by Reference Manager. It adjusts its working copy as it builds the instrument target. Original files, stored curves, bus trims and the reference audio remain unchanged. The same process runs for a saved blend or a compatible project state. Each recording is checked before averaging.

The original green line was a median. The new line is the arithmetic mean of the usable songs at each frequency, measured in relative dB. Every distinct song gets one vote. The shading still shows typical variation across songs and sections, plus Extra range. It always encloses the average. Agreement and the new reliability check answer different questions. Many references can agree on a frequency that is difficult to separate.

On an instrument, **More → Calibrate instrument targets on this instance** toggles the comparison. It defaults to on and is recalled with that instance. Turning it off lets you compare with the original measurements, using the new equal-weight average. The full mix uses the original song. User-measured targets have no separation correction. When mixed with a separated bass reference they share the same level-matching convention.

| What you saved | How the plugin uses it |
| --- | --- |
| Version 2 specialist song or capture | HTDemucs FT calibration |
| Standard-model fallback | Standard HTDemucs calibration |
| Complete older Manager profile with matching instrument and master levels but no model tag | Assumed to be standard HTDemucs, the original Manager's model |
| Blend containing both generations | Each song's own model, with one vote per distinct full-mix curve. An FT reanalysis takes priority over an identical legacy curve. |
| Partial profile without usable model information, unknown engine or manual target | Keep original curve. No speculative model correction. |

If you want the new specialist separation itself for an older song, reanalyse the recording or recapture it. The saved measurements cannot recover missing audio. To use calibration alone, keep your presets. When opening an older Logic project that uses the **original** BA Mix Scope, the original AU will still run. Load the shared target in **BA Mix Scope 2** to use 2.1.

## What I would trust

At 100 Hz the FT drum estimate in this test often read high. The calibration moves the reference target down 1.93 dB there. Across 30 reserved songs this reduced mean absolute error in that band from 2.84 to 1.78 dB. That does **not** mean your kick needs a 1.93 dB cut. Your own audio is compared with the corrected target.

| FT instrument | Active bands before | Active bands after | Frequencies excluded as EQ centres |
| --- | ---: | ---: | --- |
| Drums | 2.07 dB | 1.46 dB | None by default |
| Bass | 5.21 dB | 2.16 dB | 630 Hz and above |
| Guitars and other accompaniment | 2.59 dB | 2.46 dB | 40, 63, 10,000 and 16,000 Hz |
| Vocals | 0.99 dB | 0.95 dB | 40, 63 and 100 Hz |

These are average absolute errors over active bands for each role. A song with more active bands contributes more measurements to its role row. The complete table of [112 engine, role and frequency combinations](calibration.csv) includes the number of usable recordings, measured bias, adjustments, EQ guard and all-band errors. Some individual bands or songs got worse. The four-stem model still groups guitars, keyboards and other accompaniment together.

## How the calibration was tested

We used 144 seven-second excerpts from the public [MUSDB18 sample release](https://github.com/sigsep/sigsep-mus-db/releases/tag/v0.4.0) and compared the separately recorded drum, bass, accompaniment and vocal tracks against estimates made from the full mix. Both versions of HTDemucs ran locally on CPU runners using fixed inference settings. No user recordings were involved.

- The 94 training excerpts estimated bias. Some can overlap the separator's own training material.
- The tuning set included the ten test excerpts inspected in the earlier benchmark plus ten more. Only this development material informed the choice of tonal offsets and bass anchor.
- The remaining 30 songs were reserved for checking those corrections. We excluded a role if its estimate or its recorded stem was silent or over 18 dB quieter than the mix. The 30 songs yielded 114 FT and 113 standard stem comparisons.
- Active bands are within 35 dB of the strongest band on **both** sides. All-band results also include near-silent regions. We averaged absolute errors within each song and then across songs.

| Engine | All bands before → after | Active bands before → after | 95% bootstrap interval for reduction across all bands |
| --- | --- | --- | --- |
| HTDemucs FT | 3.48 → 3.23 dB | 2.42 → 1.74 dB | 0.13–0.37 dB |
| Standard HTDemucs | 3.50 → 3.25 dB | 2.42 → 1.81 dB | 0.13–0.36 dB |

These are tonal target errors. They measure neither fader accuracy nor perceived improvement. A trial of automatic relative-level offsets made a difference of less than 0.01 dB on average using all available groups. We left fader targets alone. We also tested distributing the difference between the original mix and summed estimates across instruments by local spectral energy. The all-band benefit with FT averaged just 0.02 dB and its interval included zero. That extra processing was left out. The installed separator remains the same four specialists, with a standard fallback. Calibration is applied to the measurements.

### How the numbers are used

1. Normally both sides are matched using the average of the 160 Hz through 4 kHz bands. For calibrated bass the five bands from 40 to 250 Hz now set the comparison level on both sides, including in the EQ response model. This avoids letting faint upper harmonics set the bass level. The stored bass range is shifted by the same amount as its centre. No individual section audio is needed.
2. Use 70% of the opposite of each signed median error. Require a 95% song-bootstrap interval excluding zero, at least 30 fitting and eight tuning examples for the role, and at least 20 active examples at the frequency. Require a candidate of at least 0.1 dB and a tuning improvement of at least 0.03 dB. Restore the anchor mean and cap adjustments at ±2 dB. The common level adjustment can shift other bands slightly. Retain a role's vector only when overall tuning error falls.
3. A band with fewer than 15 active training examples or a median residual of at least 3 dB gets no EQ centre. The intermediate guard adds 0.75 dB of tolerance for fewer than 30 active examples or median residual of at least 1.5 dB. In the CSV the guard values 0, 1 and 2 mean standard, cautious and withheld. Agreement, signal and Extra range checks still apply.
4. The EQ decision also allows for the 90th percentile of absolute active-band training error. This is a minimum tolerance around the target. For blends we average the tolerances and divide by the square root of the song count, capped at four songs for this calculation. This scaling is a heuristic. The worst guard among the represented models applies. The visible shading stays independent of this extra EQ tolerance.

### Would it still suggest EQ for a correct part?

We replayed the measured errors through the actual EQ fitting function with a 1 dB margin and one reference. The source represented the exact recorded stem. Ideally there would be no moves. The initial test prompted the final extra tolerance rule, so the following is a development check using those same errors. It is **not** a second independent evaluation.

| Engine | Original comparisons with advice | After calibration and guards | Total suggested moves before → after |
| --- | ---: | ---: | ---: |
| FT | 93 of 114 | 41 of 114 | 224 → 71 |
| Standard | 100 of 113 | 45 of 113 | 226 → 70 |

There are still false suggestions. More caution also means missing some genuine differences. With simulated ±6 dB bells at 100 Hz on drums and bass or 2.5 kHz on vocals and accompaniment, FT suggestions improved the affected band by more than 0.5 dB in 173 of 228 cases, down from 188. They worsened it by more than 0.5 dB in seven cases, down from 30. This sensitivity test uses the fitter's own response model with the original activity masks. It does not establish how a particular external EQ will sound. The excerpts are short, encoded samples. A complete mastered recording, a different genre, a streaming capture or a blend can behave differently.

## Reproduce the checks

The [measurement archive](measurement-errors.zip) contains numerical errors and activity masks only. No audio is redistributed. Unpack it in an empty folder called measurements. From the repository root with NumPy installed, run the following commands.

```sh
python3 fit_calibration.py measurements
c++ -std=c++17 -O2 tests/AdviceAudit.cpp -o advice
python3 tests/advice_input.py measurements | ./advice
```

The generator writes Calibration.h and docs/calibration.csv. The indices match the sorted and hashed split in measure_calibration.py. The std prefix denotes the [standard run](https://github.com/52chick52/BA-Mix-Scope/actions/runs/50485572981) and audit denotes the [FT run](https://github.com/52chick52/BA-Mix-Scope/actions/runs/50485494339). Run the optional Measure reference errors workflow to regenerate the measurements from the public archive. Rename the extracted results.jsonl files with the engine prefix and a unique part number, for example audit-0.jsonl. Different CPU and decoder builds can give slightly different floating-point results.
