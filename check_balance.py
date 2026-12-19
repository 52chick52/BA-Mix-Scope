"""Compare the live bus meter with the offline K-weighting on known stems.

Pass the MUSDB18 sample ZIP and the path to the MusicBalance test program.
Needs FFmpeg, NumPy and a little-endian machine. No model or network needed.
"""
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
from zipfile import ZipFile

import numpy as np

from check_music import TRACKS, decode
from References import k_powers


def write_case(folder, index, stems):
    # One 200 ms interval at 44.1 kHz contains 8820 stereo samples.
    n = min(track.shape[1] for track in stems) // 8820
    audio = np.array([stem[:, :8820*n] for stem in stems])
    blocks = np.moveaxis(audio.reshape(4, 2, n, 8820), 2, 0)
    blocks.tofile(folder / f'live{index}.raw')
    powers = np.array([k_powers(stem, 44100) for stem in audio])
    with (folder / f'live{index}.expected').open('w') as out:
        for stop in range(1, n + 1):
            recent = powers[:, max(0, stop-100):stop]
            gates = [.1 * p[p > 1e-10].mean() if (p > 1e-10).any() else np.inf
                     for p in recent]
            active = recent >= np.maximum(1e-10, np.array(gates)[:, None])
            shared = active.all(axis=0)
            if stop < 5 or not active[:, -2:].any(axis=1).all() or shared.sum() < 10:
                print(0, 0, 0, 0, 0, file=out)
            else:
                db = 10 * np.log10(recent[:, shared].mean(axis=1))
                print(shared.sum(), *(db - db.mean()), file=out)


if __name__ == '__main__':
    binary = Path(sys.argv[2]).resolve()
    with ZipFile(sys.argv[1]) as archive, TemporaryDirectory() as tmp:
        directory = Path(tmp)
        path = directory / 'test.mp4'
        for i, name in enumerate(TRACKS):
            path.write_bytes(archive.read(f'test/{name}.stem.mp4'))
            write_case(directory, i, [decode(path, stream) for stream in range(1, 5)])
        subprocess.run([binary, str(len(TRACKS))], cwd=tmp, check=True)
