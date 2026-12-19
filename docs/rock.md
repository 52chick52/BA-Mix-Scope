# Dense rock level target

Choose **Dense rock** in the Balance section on the Mix bus. Play a full chorus with the vocal, guitars, bass and drums together. This preset changes only the level comparison. Your reference still supplies the EQ curves. No song downloads are needed to use the preset.

We analysed 11 full hard rock recordings and retained 373.6 seconds of simultaneous playing from 9 songs by 6 artists. This is a small sample of independent releases from 2011–2017. Treat it as a starting point. Vocal presence depends on timbre, masking, arrangement and performance as well as measured level. A different rock production may call for a different balance.

With all four groups linked, the centres are approximately

| Drums | Bass | Guitars / other | Vocals |
| ---: | ---: | ---: | ---: |
| -0.5 dB | -3.7 dB | +2.4 dB | +1.8 dB |

These figures are relative to the average of the four bus levels in dB. They are neither fader positions nor absolute loudness. With fewer groups, each recording is centred again using just those groups. A gain change shared by every bus cancels out. The display shows the difference from the centre. The range includes the middle half of the song measurements and extends at least 1 dB either side of the centre.

## How the preset was measured

1. Select CC BY 3.0 tracks tagged hard rock in the [MTG-Jamendo metadata](https://github.com/MTG/mtg-jamendo-dataset/blob/master/data/raw_30s_cleantags_50artists.tsv), with at most two songs per artist. Check the full recordings against the hashes in [measure_rock.py](../measure_rock.py).
2. Estimate four parts with the fine-tuned HTDemucs ensemble. Guitars share a group with keys and other accompaniment. These estimates can contain leakage, especially in a loud master. We do not have the original multitracks.
3. Measure each part and the mix in 200 ms frames with K-weighting. Keep frames within 6 dB of the mix's 90th percentile where every part is active, within 10 dB of its own mean audible power and within 24 dB of the mix.
4. Rank four-second windows by the number of qualifying frames, breaking ties by mix energy. Require at least 60% overlap, pick non-overlapping windows covering up to about a fifth of the recording and retain only qualifying frames. This detects busy passages without knowing the song structure.
5. For this preset, discard tracks with a weak part or under ten seconds of usable overlap. Average each part's power over exactly the same selected frames. Convert to dB and subtract the mean of the four dB values per song. Compute per-group medians with each song counted once, then centre the result again. The relative dB measurements are in [RockLevels.h](../RockLevels.h).

The [measurement run](https://github.com/52chick52/BA-Mix-Scope/actions/runs/50512668241) records the selected frame counts and measured levels. The manual workflow can repeat this study. Separation estimates may vary slightly between runs.

## Recording credits

All recordings below were released under [Creative Commons Attribution 3.0](https://creativecommons.org/licenses/by/3.0/). Each title links to its Jamendo source. We separated and filtered recordings for numerical analysis. Only derived level data is distributed. The artists and Jamendo do not endorse this preset.

| Artist | Song | Year | Overlap in seconds | Preset |
| --- | --- | ---: | ---: | --- |
| Abrids | [postman's son](https://www.jamendo.com/track/759137) | 2011 | 26.2 | Included |
| Abrids | [deep sweet sliding](https://www.jamendo.com/track/759146) | 2011 | 2.4 | Excluded, under 10 s |
| Shearer | [Warmachine](https://www.jamendo.com/track/1032333) | 2013 | 36.8 | Included |
| Shearer | [Mindset](https://www.jamendo.com/track/1032340) | 2013 | 48.0 | Included |
| monotone | [Hate](https://www.jamendo.com/track/1221533) | 2015 | 54.2 | Included |
| Fobos & Deimos | [Город](https://www.jamendo.com/track/1383727) | 2016 | 40.0 | Included |
| Fobos & Deimos | [Endless night](https://www.jamendo.com/track/1387152) | 2016 | 0.0 | Excluded, weak vocals |
| Yon Cuyan | [Perdido en el mundo](https://www.jamendo.com/track/1393516) | 2016 | 45.4 | Included |
| Yon Cuyan | [Gira](https://www.jamendo.com/track/1393523) | 2016 | 40.0 | Included |
| VITNE | [Lost and Found](https://www.jamendo.com/track/1419657) | 2017 | 43.0 | Included |
| VITNE | [Make Believe](https://www.jamendo.com/track/1419659) | 2017 | 40.0 | Included |
