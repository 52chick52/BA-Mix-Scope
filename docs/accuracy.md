# How reliable are the readings?

**Use the full mix for the most direct comparison.** It comes from the original audio. Each instrument target is an estimate. The green marks describe similarity between reference songs. They cannot verify how well the instruments were separated.

## Real music

We compared standard HTDemucs with the four fine-tuned specialists on 10 seven-second excerpts from the MUSDB18 sample test set. All four parts were active. We ranked test clips by the level of the quietest original stem relative to the complete song, then used the 10 highest. This deliberately tests simultaneous instruments. It does not represent a random selection of music or complete songs. The test uses the recorded mix and its labelled stems, with no training or fitting to those songs.

The figures are mean absolute differences in dB. Lower is closer. **Level** compares the estimated stem RMS with the actual stem RMS. **Shape** compares relative tonal balance across all 14 bands, including very quiet ones. A bass stem can have roughly the right volume and substantial error in its upper harmonics. The table includes all estimates before any guard is applied.

| Part | Level, standard | Level, FT | Shape, standard | Shape, FT |
| --- | ---: | ---: | ---: | ---: |
| All | 0.94 | 0.92 | 3.64 | 3.53 |
| Drums | 0.62 | 0.61 | 1.43 | 1.48 |
| Bass | 0.42 | 0.46 | 8.20 | 7.43 |
| Other | 1.67 | 1.71 | 2.67 | 2.69 |
| Vocals | 1.05 | 0.92 | 2.27 | 2.54 |

The average gain was small and concentrated in a few estimates. FT was closer for 16 of the 40 individual level estimates and 17 of the 40 tonal shapes. Its largest improvement in mean tonal error was on bass, where substantial error remains. No selected stem fell below the quiet-stem threshold.

The largest absolute level error with the specialist models was **3.90 dB** for other on *Hollow Ground - Ill Fate*. These figures are errors in individual stem estimates. They are different from the differences displayed in Balance, which recentres the active groups. Averages can hide large errors on a particular song. This test does not establish an accuracy percentage, a perceptual preference, or superiority to every other separator.

See [per-excerpt results](levels.csv). To reproduce, run `python check_music.py /path/to/musdb18-sample.zip` with the helper's Python dependencies and FFmpeg. The [MUSDB18 sample archive](https://github.com/sigsep/sigsep-mus-db/releases/tag/v0.4.0) is provided by the dataset publisher. This repository contains no sample audio. Both methods use CPU inference with no random shifts. The recording-level and spectrum differences can be reproduced without any judgement about weak stems.

## Deliberate overlap test

We synthesised a rhythm section and a chord. In the last example we assigned a sustained 110 Hz note to the accompaniment, where a separator can easily interpret it as part of the bass. The figures are estimated RMS minus original RMS in dB. Minus means the estimate came back quieter.

| Accompaniment | Drums, FT | Bass, FT | Other, standard | Other, FT |
| --- | ---: | ---: | ---: | ---: |
| Clean chord | −0.03 | +0.02 | −2.35 | −1.19 |
| Distorted chord | −0.08 | +0.01 | −1.24 | −0.41 |
| Chord and sustained note | +0.06 | +1.62 | −20.56 | −11.84 |

In the final example, the FT accompaniment was 19.04 dB below the mix. The 18 dB quiet-stem guard excludes that target. This example influenced our choice of threshold and cannot serve as an independent validation of the guard. Very quiet real instruments can be excluded too. The guard does not detect louder separation errors. Check unusual suggestions by listening to the parts together.

Run `python check_separation.py --engine htdemucs` and then `python check_separation.py --engine htdemucs_ft` to repeat. Neither procedure is required to use the plugin.
