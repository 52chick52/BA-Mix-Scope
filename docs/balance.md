# Checking the vocal meter in 2.3

## What went wrong

We recreated a false low vocal reading using the 2.2 processor at 48 kHz with four linked stereo groups. Each group had an equal reference level. The vocal played 3 dB louder than the others, stopped for four seconds, then returned at exactly its previous level. This is a controlled signal test. It cannot establish the cause in any particular Logic project.

The meter in 2.2 averaged silence into the vocal level. It could still display a deficit after the voice returned. The new meter leaves gaps out of the average, clears an inactive reading and waits for enough audio before showing another number.

| Point in the test | 2.2 vocal vs target | 2.3 vocal vs target |
| --- | ---: | ---: |
| Before the break | +2.25 dB | +2.25 dB |
| Four seconds into the break | −4.27 dB | Waiting |
| 0.1 seconds after return | −3.38 dB | Waiting |
| 0.5 seconds after return | −1.40 dB | +2.25 dB |
| Two seconds after return | +1.00 dB | +2.25 dB |

A 3 dB boost raises the average of four groups by 0.75 dB. That leaves a 2.25 dB difference for the vocal. This test used the **My refs** setting with an older, unweighted target. In either dense mode, all of the linked groups must have enough recent overlapping audio for the table to compare them.

## Music and trim checks

The ten MUSDB18 sample clips from our [earlier test](accuracy.md) have labelled instrument stems. We fed those stems directly into four instances of the processor at 44.1 kHz in blocks of up to 128 samples. Every 200 ms we compared **Yours** with a separate offline calculation on the same audio. This comparison used the time-domain filters in the plugin and the frequency-domain calculation in the reference helper. Both used the same activity rules.

- The plugin displayed 227 sets of readings and withheld 113 during warm-up or insufficient overlap. All matched the expected availability.
- The largest numerical difference between the two level calculations was below 0.001 dB. At each usable point a temporary 6 dB vocal cut moved the displayed vocal by −4.5 dB and the other three groups by +1.5 dB each.
- A separate test of the audio output checked the actual gain after the ramp. Tests also covered a master gain change, a downstream fader, muted monitors, duplicate roles and both directions of vocal adjustment around the [Dense rock](rock.md) centre.

These checks establish that the live meter implements its level calculation consistently. The music test bypassed separation by using known stems. It cannot measure the error in separating a finished master, judge vocal intelligibility or tell you the right artistic balance.

## Repeating the tests

The [processor tests](../tests/BalanceTest.h) run in the Intel Mac build. To repeat the separate music comparison, use the [MUSDB18 sample archive](https://github.com/sigsep/sigsep-mus-db/releases/tag/v0.4.0), Python with NumPy, FFmpeg and a JUCE 8.0.6 source checkout. Configure the tests directory with JUCE_ROOT pointing to the checkout and build the optional MusicBalance target. Run `python3 check_balance.py /path/to/musdb18-sample.zip /path/to/MusicBalance` from the repository root. The script decodes ten clips into a temporary directory and removes them on exit. None of these test tools are required in Logic.
