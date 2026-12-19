"""Offline reference preparation for BA Mix Scope."""
import json
from pathlib import Path
import numpy as np

N = 8192
HZ = [40, 63, 100, 160, 250, 400, 630, 1000, 1600, 2500, 4000, 6300, 10000, 16000]


def measure(audio, rate):
    # Keep one vote per recording, independent of its overall gain.
    bins = np.fft.rfftfreq(N, 1 / rate)
    window = np.hanning(N)
    channels = audio.shape[0]
    blocks = audio.shape[1] // N
    if not blocks or channels not in (1, 2):
        raise ValueError("Expected at least one mono or stereo window")
    indices = [np.flatnonzero((bins >= f/1.26) & (bins < f*1.26)) for f in HZ]
    bands = np.zeros((blocks, len(HZ)))
    power = np.zeros(blocks)
    peaks = np.zeros(blocks)
    side = 0.
    for start in range(0, blocks, 32):
        end = min(start+32, blocks)
        block = audio[:, start*N:end*N].reshape(channels, -1, N)
        power[start:end] = np.mean(block**2, axis=(0,2), dtype=np.float64)
        peaks[start:end] = np.max(np.abs(block), axis=(0,2))
        if channels == 2:
            side += np.sum((block[0]-block[1])**2, dtype=np.float64)/(4*N)
        fft = (abs(np.fft.rfft(block * window))**2).sum(axis=0)
        for b, idx in enumerate(indices):
            bands[start:end,b] = fft[:,idx].sum(axis=1)
    total = power.sum()
    if not np.isfinite(total) or total <= 0:
        raise ValueError("Silent or invalid audio")

    def shape(values):
        db = 10*np.log10(np.maximum(1e-20,values))
        return db-db[...,3:11].mean(axis=-1,keepdims=True)

    centre = shape(bands.mean(axis=0))
    # Overlapping eight-second passages. Exclude near-silent stem bleed.
    size = min(blocks, max(1,round(rate*8/N)))
    starts = list(range(0, blocks-size+1, max(1,size//2)))
    if starts[-1] != blocks-size:
        starts.append(blocks-size)
    section_power = np.array([power[i:i+size].mean() for i in starts])
    sections = np.array([bands[i:i+size].mean(axis=0) for i in starts])
    sections = sections[section_power >= section_power.max()*0.001]
    low, high = np.percentile(shape(sections),[10,90],axis=0)
    crest = 10*np.log10(np.maximum(1,peaks**2/np.maximum(1e-30,power)))
    return dict(eq=centre.tolist(), db=float(10*np.log10(total/blocks)),
                lower=np.minimum(low,centre).tolist(),upper=np.maximum(high,centre).tolist(),
                width=float(100*side/total),crest=float(np.dot(power,crest)/total))


def load_model():
    """Prefer the four source-specific Demucs specialists. Never hide a downgrade."""
    from demucs.pretrained import get_model
    try:
        return get_model('htdemucs_ft').cpu().eval()
    except (OSError, RuntimeError, EOFError) as error:
        print(f'Specialist models unavailable ({error}). Using standard HTDemucs.', flush=True)
    return get_model('htdemucs').cpu().eval()


def engine(model):
    return 'htdemucs_ft' if len(model.models) == 4 else 'htdemucs'


def mark_reliability(result, levels, method):
    # Model agreement is only a warning heuristic. Related models can share errors.
    for j, role in enumerate(('drums', 'bass', 'other', 'vocals')):
        row = result[role]
        spread = float(np.ptp(levels[:, j]))
        row.update(engine=method, weak=bool(row['db'] < result['master']['db'] - 24
                                           or spread > 4.0))


def analyse(path, model, status=None):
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
    result['master'].update(engine='original', weak=False)
    mono = mix.mean(0)
    scale = mono.std()
    if scale < 1e-8:
        raise ValueError("No usable centre signal")
    mix = ((mix - mono.mean()) / scale)[None]
    del mono
    roles = ('drums', 'bass', 'other', 'vocals')
    weights = np.asarray(model.weights)
    if tuple(model.sources) != roles or not (np.array_equal(weights, np.eye(4)) or
                                             np.array_equal(weights, np.ones((1, 4)))):
        raise ValueError("Unsupported separation model")
    # The official htdemucs_ft bag assigns one specialist to each source. Keep only
    # that source's measurements after each pass, avoiding a second song-length
    # tensor of all four stems. Reuse the other outputs to check level agreement.
    levels = np.zeros(weights.shape)
    with torch.inference_mode():
        for i, specialist in enumerate(model.models):
            if status:
                status(f'{i+1}/{len(model.models)}')
            estimates = apply_model(specialist, mix, split=True, shifts=0, progress=True)[0]
            for j, role in enumerate(roles):
                stem = estimates[j]
                values = stem.numpy()
                rms = np.sqrt(np.einsum('ij,ij->', values, values, dtype=np.float64)
                              / values.size)
                if not np.isfinite(rms):
                    raise ValueError("Invalid separated audio")
                levels[i, j] = 20 * np.log10(max(rms, 1e-12))
                if weights[i, j]:
                    if rms == 0:
                        result[role] = dict(eq=[0.] * 14, db=-300.)
                    else:
                        result[role] = measure((stem * scale).numpy(), rate_out)
            del values, stem, estimates
    mark_reliability(result, levels, engine(model))
    return result


def main():
    import subprocess
    import torch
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
    model = load_model()
    songs = {}
    for i, path in enumerate(files):
        print("Separating", Path(path).name, flush=True)
        songs[str(i)] = analyse(path, model)
    target.write_text(json.dumps({'songs': songs}, allow_nan=False))
    subprocess.run(['open', '-R', str(target)], check=True)
    print("In BA Mix Scope choose Import targets and select this JSON file.")



def batch(directory):
    import hashlib
    import os
    import torch
    root = Path(directory)
    progress = root / 'progress'
    files = []
    for name in json.loads((root/'files.json').read_text()):
        path = Path(name)
        candidates = sorted(path.rglob('*')) if path.is_dir() else [path]
        files.extend(p for p in candidates if p.is_file() and not p.name.startswith('.')
                     and p.suffix.lower() in {'.mp3','.wav','.aif','.aiff','.flac'})
    files = list(dict.fromkeys(files))
    if not files:
        progress.write_text('No MP3, WAV, AIFF or FLAC files found.')
        return
    cache = Path.home()/'Library'/'Caches'/'BA Mix Scope'/'htdemucs-ft-v3'
    cache.mkdir(parents=True,exist_ok=True)
    torch.set_num_threads(2)
    songs = {}
    titles = {}
    model = None
    for i, path in enumerate(files):
        def report(stage):
            progress.write_text(f'{i+1}/{len(files)}   {stage}   {path.name}')
        report('Preparing')
        try:
            # Invalidate replaced files even when their size and timestamp match.
            with path.open('rb') as stream:
                key = hashlib.file_digest(stream, 'sha256').hexdigest()
            saved = cache/(key+'.json')
            if saved.exists():
                data = json.loads(saved.read_text())
            else:
                if model is None:
                    model = load_model()
                label = 'Specialists' if engine(model) == 'htdemucs_ft' else 'Standard fallback'
                data = analyse(path, model, lambda step: report(f'{label} {step}'))
            # A standard fallback must never masquerade as a specialist cache hit.
            if not saved.exists() and data['drums']['engine'] == 'htdemucs_ft':
                tmp = saved.with_suffix(f'.{os.getpid()}.tmp')
                tmp.write_text(json.dumps(data,allow_nan=False))
                tmp.replace(saved)
            songs[str(i)] = data
            titles[str(i)] = path.stem
        except Exception as exc:
            print(path.name, exc, flush=True)
    summary = f'Loaded {len(songs)} of {len(files)} songs.'
    if model is not None and engine(model) != 'htdemucs_ft':
        summary += ' Used standard fallback. Retry online for specialists.'
    if len(songs) < len(files):
        summary += ' Check files and first-run model download.'
    progress.write_text(summary)
    if songs:
        (root/'ready.json').write_text(json.dumps({'songs':songs,'titles':titles},allow_nan=False))


if __name__ == '__main__':
    import sys
    if len(sys.argv)==3 and sys.argv[1]=='--batch':
        batch(sys.argv[2])
    else:
        main()
