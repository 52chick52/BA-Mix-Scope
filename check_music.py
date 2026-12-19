"""Small offline test on the 7 s MUSDB18 sample release.

Use a Python environment with the analysis dependencies and FFmpeg available
on PATH. Pass the local sample ZIP, no audio is published by this script.
https://github.com/sigsep/sigsep-mus-db/releases/tag/v0.4.0
"""
from pathlib import Path
from zipfile import ZipFile
import json
import subprocess
import sys
import tempfile
import time

import numpy as np
from References import analyse, measure

# Rank test clips by the level of the quietest stem relative to each mix.
# Take the top ten so that all four instruments are prominent.
TRACKS = [
    'Raft Monk - Tiring',
    'The Easton Ellises - Falcon 69',
    'BKS - Bulldozer',
    'Georgia Wonder - Siren',
    'Hollow Ground - Ill Fate',
    "Ben Carrigan - We'll Talk About It All Tonight",
    'Bobby Nobody - Stitch Up',
    'The Long Wait - Dark Horses',
    'Girls Under Glass - We Feel Alright',
    'Moosmusic - Big Dummy Shake',
]
ROLES = ['drums', 'bass', 'other', 'vocals']


def decode(path, stream):
    data = subprocess.check_output([
        "ffmpeg", "-loglevel", "error", "-threads", "1", "-i", path, "-map",
        f"0:a:{stream}", "-c:a", "pcm_f32le", "-f", "f32le", "-"
    ])
    return np.frombuffer(data, dtype="<f4").reshape(-1, 2).T


def evaluate(archive, tmp):
    import soundfile as sf
    from demucs.pretrained import get_model

    models = {name: get_model(name).cpu().eval() for name in ['htdemucs', 'htdemucs_ft']}
    for title in TRACKS:
        stems = tmp / 'track.mp4'
        stems.write_bytes(archive.read(f'test/{title}.stem.mp4'))
        path = tmp / 'mix.wav'
        sf.write(path, decode(stems, 0).T, 44100, subtype='FLOAT')
        truth = {role: measure(decode(stems, i), 44100) for i, role in enumerate(ROLES, 1)}
        for name, model in models.items():
            start = time.time()
            result = analyse(path, model)
            for role in ROLES:
                estimated = result[role]
                level_error = estimated['db'] - truth[role]['db']
                eq_error = np.abs(np.array(estimated['eq']) - truth[role]['eq'])
                print(json.dumps(dict(
                    title=title, engine=name, role=role, db_error=level_error,
                    mean_abs_band_error=float(eq_error.mean()), weak=estimated['weak'],
                    seconds=round(time.time()-start, 2)
                )), flush=True)


if __name__ == "__main__":
    import torch
    torch.set_num_threads(1)
    with ZipFile(sys.argv[1]) as archive, tempfile.TemporaryDirectory() as tmp:
        evaluate(archive, Path(tmp))
