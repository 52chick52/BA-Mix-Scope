# How BA Mix Scope 2.2.0 uses saved references

**Load a song or blend in My references.** The plugin uses the same instrument corrections, arithmetic mean and shaded range as version 2.1. It reads each song’s measurements and applies any correction to a working copy before averaging. Original files, stored curves, bus trims and reference audio stay unchanged. The same process works for compatible saved project states.

**Your 20-second reading is compared with the visible shading.** Each distinct usable song contributes equally in dB. The shading encloses the average and shows typical variation across songs and sections, plus **Extra range**. A blend gives one combined target for each band. The displayed number is the difference from its centre. A reading inside the range, including either edge, is green **IN**. A reading above the range is amber **CUT**. A reading below it is amber **BOOST**.

Version 2.2 removes the agreement and calibration messages from the AU. Agreement, per-band confidence checks, signal floors and extra hidden tolerances no longer block an EQ suggestion. A stem flagged as weak is still left out of the target before averaging. The EQ panel proposes up to three manual bells at a time, capped at ±2 dB on the mix bus and ±4 dB on instrument buses. Try one move and remeasure the same passage. If a band is more than 35 dB below the strongest band in the reading or the target, the fitter gives it less weight and limits its starting move to ±1 dB. The band still shows its position and direction.

## Which measurements receive a correction?

| What you saved | How the plugin uses it |
| --- | --- |
| Version 2 specialist song or capture | HTDemucs FT calibration |
| Standard-model fallback | Standard HTDemucs calibration |
| Complete older Manager profile with matching levels and a missing model tag | Assumed to be standard HTDemucs, the original Manager's model |
| Blend containing both generations | Each song's own model, with one vote per distinct full-mix curve. An FT reanalysis takes priority over an identical legacy curve. |
| Partial profile without usable model information, unknown engine or manual target | Keep original curve. No speculative model correction. |

To separate an older song with the specialist models, reanalyse the recording or capture it again. Existing measurements already support the corrections described here when the model can be identified. Older Logic projects using the original **BA Mix Scope** still use that AU. Load the shared target in **BA Mix Scope 2** to use this version.

## What changes when every band follows the shading?

We replayed errors from 30 short excerpts through the old and new EQ calculations. Each test compared a recorded instrument to the separated estimate of that **same instrument**, with a single reference, a fixed ±1 dB range and no additional section spread. We also simulated a ±6 dB EQ change at 100 Hz for drums and bass or 2.5 kHz for vocals and accompaniment. We counted a change larger than 0.5 dB toward the original as an improvement and one larger than 0.5 dB away as a worsening.

| Separator and version | Already matched stems with advice | Simulated changes improved | Simulated changes worsened |
| --- | ---: | ---: | ---: |
| HTDemucs FT 2.1 | 41 of 114 | 173 of 228 | 7 of 228 |
| HTDemucs FT 2.2 | 113 of 114 | 202 of 228 | 10 of 228 |
| Standard HTDemucs 2.1 | 45 of 113 | 173 of 226 | 5 of 226 |
| Standard HTDemucs 2.2 | 111 of 113 | 201 of 226 | 6 of 226 |

**The tradeoff is more false suggestions with a narrow range.** In 2.2 an amber label tells you a band crossed the visible edge. The difference can come from the separation itself. In this test the new method also corrected more of the simulated EQ changes. These results reuse the test data that informed development. They use a fixed presence mask and the same digital bell model as the fitter. Full songs and multi-song blends can have much wider shading. These figures cannot predict how often you will see a suggestion in a Logic project or whether you will prefer the sound.

## Historical measurements from version 2.1

The following results describe the version 2.1 calibration study. The tonal corrections still apply in 2.2. The EQ exclusions and advice counts below are historical. They do not describe the current visible-range rule.

At 100 Hz the FT drum estimate in this test often read high. The calibration moves the reference target down 1.93 dB there. Across 30 reserved songs this reduced mean absolute error in that band from 2.84 to 1.78 dB. This changes the reference target. Any move on your kick depends on where your own reading falls within or beyond the shading.

| FT instrument | Active bands before | Active bands after | EQ centres excluded in 2.1 only |
| --- | ---: | ---: | --- |
| Drums | 2.07 dB | 1.46 dB | None by default |
| Bass | 5.21 dB | 2.16 dB | 630 Hz and above |
| Guitars and other accompaniment | 2.59 dB | 2.46 dB | 40, 63, 10,000 and 16,000 Hz |
| Vocals | 0.99 dB | 0.95 dB | 40, 63 and 100 Hz |

These are average absolute errors over active bands for each role. A song with more active bands contributes more measurements to its role row. The complete table of [112 engine, role and frequency combinations](calibration.csv) includes the number of usable recordings, measured bias, adjustments, EQ guard and all-band errors. Some individual bands or songs got worse. The four-stem model still groups guitars, keyboards and other accompaniment together.

## How the 2.1 calibration was tested

We used 144 seven-second excerpts from the public [MUSDB18 sample release](https://github.com/sigsep/sigsep-mus-db/releases/tag/v0.4.0) and compared the separately recorded drum, bass, accompaniment and vocal tracks against estimates made from the full mix. Both versions of HTDemucs ran locally on CPU runners using fixed inference settings. No user recordings were involved.

- The 94 training excerpts estimated bias. Some can overlap the separator's own training material.
- The tuning set included the ten test excerpts inspected in the earlier benchmark plus ten more. Only this development material informed the choice of tonal offsets and bass anchor.
- The remaining 30 songs were reserved for checking those corrections. We excluded a role if its estimate or its recorded stem was silent or over 18 dB quieter than the mix. The 30 songs yielded 114 FT and 113 standard stem comparisons.
- Active bands are within 35 dB of the strongest band on **both** sides. All-band results also include near-silent regions. We averaged absolute errors within each song and then across songs.

| Engine | All bands before → after | Active bands before → after | 95% bootstrap interval for reduction across all bands |
| --- | --- | --- | --- |
| HTDemucs FT | 3.48 → 3.23 dB | 2.42 → 1.74 dB | 0.13–0.37 dB |
| Standard HTDemucs | 3.50 → 3.25 dB | 2.42 → 1.81 dB | 0.13–0.36 dB |

These results measure tonal target errors. Fader accuracy and perceived improvement require separate tests. A trial of automatic relative-level offsets made a difference of less than 0.01 dB on average using all available groups. We left fader targets alone. We also tested distributing the difference between the original mix and summed estimates across instruments by local spectral energy. The all-band benefit with FT averaged just 0.02 dB and its interval included zero. That extra processing was left out. The installed separator remains the same four specialists, with a standard fallback. Calibration is applied to the measurements.

### How the target corrections work in 2.1 and 2.2

1. Normally both sides are matched using the average of the 160 Hz through 4 kHz bands. For calibrated bass the five bands from 40 to 250 Hz set the comparison level on both sides, including in the EQ response model. This avoids letting faint upper harmonics set the bass level. The plugin shifts the bass range by the same amount as its centre when comparing. No individual section audio is needed.
2. Use 70% of the opposite of each signed median error. Require a 95% song-bootstrap interval excluding zero, at least 30 fitting and eight tuning examples for the role, and at least 20 active examples at the frequency. Require a candidate of at least 0.1 dB and a tuning improvement of at least 0.03 dB. Restore the anchor mean and cap adjustments at ±2 dB. The common level adjustment can shift other bands slightly. Retain a role's vector only when overall tuning error falls.

### Historical EQ rules used only in 2.1

Version 2.1 withheld EQ centres for bands with fewer than 15 active training examples or a median residual of at least 3 dB. It added 0.75 dB of tolerance for fewer than 30 active examples or a median residual of at least 1.5 dB. The CSV labels those rules 0 for standard, 1 for cautious and 2 for withheld.

The 2.1 fitter used the 90th percentile of absolute active-band training error as a minimum tolerance around the target. For blends it averaged the tolerances and divided by the square root of the song count, capped at four songs for this calculation. This scaling was a heuristic. The most cautious rule among the represented models applied. The visible shading was independent of this extra tolerance.

### How often did 2.1 suggest EQ for a correct part?

We replayed the measured errors through the actual EQ fitting function with a 1 dB margin and one reference. The source represented the exact recorded stem. Ideally there would be no moves. The initial test prompted the final extra tolerance rule, so the following is a development check using those same errors. The check reuses the development data.

| Engine | Original comparisons with advice | After calibration and guards | Total suggested moves before → after |
| --- | ---: | ---: | ---: |
| FT | 93 of 114 | 41 of 114 | 224 → 71 |
| Standard | 100 of 113 | 45 of 113 | 226 → 70 |

Version 2.1 still produced false suggestions and missed some genuine differences. With simulated ±6 dB bells at 100 Hz on drums and bass or 2.5 kHz on vocals and accompaniment, FT suggestions improved the affected band by more than 0.5 dB in 173 of 228 cases, down from 188. They worsened it by more than 0.5 dB in seven cases, down from 30. This sensitivity test uses the fitter's own response model with the original activity masks. It does not establish how a particular external EQ will sound. The excerpts are short, encoded samples. A complete mastered recording, a different genre, a streaming capture or a blend can behave differently.

## Reproduce the 2.1 and 2.2 checks

The [measurement archive](measurement-errors.zip) contains numerical errors and activity masks only. No audio is redistributed. Unpack it in an empty folder called measurements. Use the source revision from the [2.1 calibration study](https://github.com/52chick52/BA-Mix-Scope/actions/runs/50485572981) for the original data collection. The current test suite includes the historical 2.1 fitter. With NumPy installed, run these commands from the repository root.

```sh
python3 fit_calibration.py measurements
c++ -std=c++17 -O2 tests/AdviceAudit.cpp -o advice
python3 tests/advice_input.py measurements | ./advice
```

The generator writes Calibration.h and docs/calibration.csv. The indices match the sorted and hashed split in measure_calibration.py. The std prefix denotes the [standard run](https://github.com/52chick52/BA-Mix-Scope/actions/runs/50485572981) and audit denotes the [FT run](https://github.com/52chick52/BA-Mix-Scope/actions/runs/50485494339). Run the optional Measure reference errors workflow to regenerate the measurements from the public archive. Rename the extracted results.jsonl files with the engine prefix and a unique part number, for example audit-0.jsonl. Different CPU and decoder builds can give slightly different floating-point results.
