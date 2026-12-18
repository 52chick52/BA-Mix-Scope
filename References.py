"""Offline reference preparation for BA Mix Scope."""
import json
from pathlib import Path
import numpy as np

N = 8192
HZ = [40, 63, 100, 160, 250, 400, 630, 1000, 1600, 2500, 4000, 6300, 10000, 16000]


def measure(audio, rate):
    # Channels first, identical bins and Hann window to the AU.
    bins = np.fft.rfftfreq(N, 1 / rate)
    window = np.hanning(N)
    total = np.zeros(len(bins))
    power = 0.
    blocks = audio.shape[1] // N
    if not blocks:
        raise ValueError("Recording too short")
    for start in range(0, blocks, 32):
        block = audio[:, start*N:min(start+32, blocks)*N].reshape(-1, N)
        power += np.sum(block**2, dtype=np.float64)
        total += (abs(np.fft.rfft(block * window))**2).sum(axis=0)
    if not np.isfinite(power) or power <= 0:
        raise ValueError("Silent or invalid audio")
    bands = [total[(bins >= f/1.26) & (bins < f*1.26)].sum() for f in HZ]
    db = 10*np.log10(np.maximum(1e-20, np.array(bands)/blocks))
    return dict(eq=(db-db[3:11].mean()).tolist(),
                db=float(10*np.log10(power/(blocks*N*audio.shape[0]))))


def analyse(path, model):
    import torch
    import torchaudio
    import soundfile as sf
    from demucs.apply import apply_model

    data, rate = sf.read(path, dtype='float32', always_2d=True)
    if data.shape[1] > 2:
        raise ValueError("Choose mono or stereo audio")
    mix = torch.from_numpy(data.T.copy())
    del data
    if mix.shape[0] == 1:
        mix = mix.repeat(2, 1)
    rate_out = model.samplerate
    if rate != rate_out:
        mix = torchaudio.functional.resample(mix, rate, rate_out)
    result = {'master': measure(mix.numpy(), rate_out)}
    mono = mix.mean(0)
    scale = mono.std()
    if scale < 1e-8:
        raise ValueError("No usable centre signal")
    with torch.inference_mode():
        stems = apply_model(model, ((mix-mono.mean())/scale)[None],
                            split=True, shifts=0, progress=True)[0]
        for name, stem in zip(model.sources, stems):
            result[name] = measure((stem*scale).numpy(), rate_out)
    return result


def main():
    import subprocess
    import torch
    from demucs.pretrained import get_model
    script = '''set songs to choose file with prompt "Select WAV, AIFF, FLAC or MP3 references" with multiple selections allowed
set paths to ""
repeat with song in songs
set paths to paths & POSIX path of song & linefeed
end repeat
return paths'''
    def dialog(code):
        return subprocess.check_output(['osascript', '-e', code], text=True).strip()
    files = dialog(script).splitlines()
    target = Path(dialog('POSIX path of (choose file name with prompt "Save library" default name "Reference Library.json")'))
    if target.resolve() in map(Path, files):
        raise ValueError("Choose a different output name")
    torch.set_num_threads(3)
    model = get_model('htdemucs').cpu().eval()
    songs = {}
    for i, path in enumerate(files):
        print("Separating", Path(path).name, flush=True)
        songs[str(i)] = analyse(path, model)
    target.write_text(json.dumps({'songs': songs}, allow_nan=False))
    subprocess.run(['open', '-R', str(target)], check=True)
    print("In BA Mix Scope choose Import targets and select this JSON file.")


if __name__ == '__main__':
    main()
