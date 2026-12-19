"""Optional CPU benchmark with known synthetic sources. No real recordings needed."""
import tempfile
from pathlib import Path

import numpy as np
import soundfile as sf
import torch
from demucs.pretrained import get_model

from References import analyse, measure


def sources():
    rng = np.random.default_rng(19)
    t = np.arange(44100 * 12) / 44100
    beat = t % .5
    kick = t % 1
    snare = (t + .5) % 1
    drums = (
        .6 * np.exp(-15 * kick) * np.sin(2 * np.pi * (55 * kick - 4 * np.exp(-35 * kick)))
        + .16 * rng.normal(size=len(t)) * np.exp(-20 * snare)
        + .05 * np.diff(rng.normal(size=len(t) + 1)) * np.exp(-60 * (t % .25))
    )
    notes = np.array([55, 55, 82.407, 73.416, 65.406, 65.406, 82.407, 82.407])
    freq = notes[np.floor(t * 2).astype(int) % len(notes)]
    bass = .19 * np.exp(-3 * beat) * np.tanh(2 * np.sin(2 * np.pi * freq * beat))
    chord = .025 * sum(np.sin(2 * np.pi * v * beat)
                       for v in [220, 330, 440, 550, 660, 880]) * np.exp(-4 * beat)
    for name, other in [('clean', chord), ('distorted', .09 * np.tanh(45 * chord)),
                        ('bass overlap', .08 * np.sin(2 * np.pi * 110 * t) + chord)]:
        yield name, {k: np.stack([v, v]) for k, v in
                     [('drums', drums), ('bass', bass), ('other', other)]}


if __name__ == '__main__':
    torch.set_num_threads(3)
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--engine', choices=['htdemucs','htdemucs_ft'], default='htdemucs_ft')
    args = parser.parse_args()
    model = get_model(args.engine).cpu().eval()
    print('Testing', args.engine)
    with tempfile.TemporaryDirectory() as folder:
        path = Path(folder) / 'mix.wav'
        for name, parts in sources():
            sf.write(path, sum(parts.values()).T, 44100, subtype='FLOAT')
            result = analyse(path, model)
            print(name, 'estimated minus original RMS in dB')
            for role, audio in parts.items():
                error = result[role]['db'] - measure(audio, 44100)['db']
                print(role, round(error, 4), 'weak' if result[role]['weak'] else '')
            print('No vocal present. Estimated vocal dBFS', round(result['vocals']['db'], 2))
