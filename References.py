"""Offline reference preparation for BA Mix Scope."""
import json
from pathlib import Path
import numpy as np

N = 8192
HZ = [40, 63, 100, 160, 250, 400, 630, 1000, 1600, 2500, 4000, 6300, 10000, 16000]


def k_powers(audio, rate):
    """One BS.1770 mean-square power per 200 ms, averaged over channels."""
    frame = int(round(rate * 0.2))
    count = audio.shape[1]
    if not count:
        return np.empty(0)
    # Overlap-save on the BS.1770 shelf and high-pass transfer functions. One
    # full 200 ms of input history makes the slower pole's tail negligible.
    size = 1 << (8 * frame - 1).bit_length()
    z = np.exp(-2j * np.pi * np.fft.rfftfreq(size))
    def section(frequency, q, numerator):
        k = np.tan(np.pi * frequency / rate)
        a0 = 1 + k / q + k*k
        b0, b1, b2 = numerator(k, q, a0)
        return ((b0 + b1*z + b2*z*z) /
                (1 + (2*(k*k - 1)*z + (1 - k/q + k*k)*z*z) / a0))

    vh = 10**(3.999843853973347 / 20)
    vb = vh**0.4996667741545416
    response = section(1681.974450955533, 0.7071752369554196, lambda k, q, a0: (
        (vh + vb*k/q + k*k) / a0, 2*(k*k - vh) / a0, (vh - vb*k/q + k*k) / a0))
    response *= section(38.13547087602444, 0.5003270373238773, lambda k, q, a0: (1, -2, 1))

    length = min(count, frame)
    frames = count // length
    batch = size // frame - 1
    powers = np.empty(frames)
    block = np.zeros((audio.shape[0], size))
    for first in range(0, frames, batch):
        stop = min(frames, first + batch)
        begin, end = first * length, stop * length
        history = min(begin, frame)
        block.fill(0)
        block[:, frame-history:frame+end-begin] = audio[:, begin-history:end]
        output = np.fft.irfft(np.fft.rfft(block) * response, n=size)
        valid = output[:, frame:frame+end-begin].reshape(audio.shape[0], -1, length)
        powers[first:stop] = np.mean(valid**2, axis=(0, 2))
    return powers


def active_k_db(audio, rate):
    """Active K-weighted level with no LUFS offset."""
    return _active_level(k_powers(audio, rate))


def _active_level(powers):
    above = powers[powers > 1e-10]
    if not len(above) or not np.isfinite(powers).all():
        return None
    kept = above[above >= .1 * above.mean()]
    return float(10 * np.log10(kept.mean()))


def dense_windows(powers):
    """Select simultaneous frames in the best non-overlapping 4 s passages.

    Input rows are the mix, drums, bass, other and vocals, in 200 ms units.
    """
    mix, *stems = np.asarray(powers, dtype=np.float64)
    n, size = len(mix), 20
    selected = np.zeros(n, dtype=bool)
    if len(stems) != 4 or n < size or not np.isfinite(powers).all():
        return selected
    together = (mix > 1e-10) & (mix >= np.percentile(mix, 90) * 10**(-6/10))
    for row in stems:
        audible = row[row > 1e-10]
        if not audible.size:
            return selected
        together &= (row > 1e-10) & (row >= .1 * audible.mean())
        together &= row >= mix * 10**(-24/10)
    counts = np.convolve(together, np.ones(size, dtype=int), mode='valid')
    energies = np.convolve(mix, np.ones(size), mode='valid')
    remaining = max(1, round(.2 * n / size))
    for start in np.lexsort((-energies, -counts)):
        if counts[start] < 12:
            break
        window = slice(start, start + size)
        if selected[window].any():
            continue
        selected[window] = True
        remaining -= 1
        if remaining == 0:
            break
    return selected & together


def _add_dense_levels(result, frames):
    roles = ('master', 'drums', 'bass', 'other', 'vocals')
    if any(key not in frames for key in roles):
        return
    powers = np.stack([frames[key] for key in roles])
    mask = dense_windows(powers)
    if mask.any():
        for role, level in zip(roles, powers[:, mask].mean(axis=1)):
            result[role]['denseKDb'] = float(10 * np.log10(level))


def measure(audio, rate, powers=None):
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
    result = dict(eq=centre.tolist(), db=float(10*np.log10(total/blocks)),
                lower=np.minimum(low,centre).tolist(),upper=np.maximum(high,centre).tolist(),
                width=float(100*side/total),crest=float(np.dot(power,crest)/total))
    active = _active_level(k_powers(audio, rate) if powers is None else powers)
    if active is not None:
        result['activeKDb'] = active
    return result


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


def mark_reliability(result, method):
    # Non-specialist outputs have zero weight in the official FT model. They
    # cannot vote on quality. Quiet parts can be dominated by bleed, so omit
    # those below about 1.6% of the mix power from automatic recommendations.
    for role in ('drums', 'bass', 'other', 'vocals'):
        row = result[role]
        row.update(engine=method, weak=bool(row['db'] < result['master']['db'] - 18))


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
    frames = {'master': k_powers(mix.numpy(), rate_out)}
    result = {'master': measure(mix.numpy(), rate_out, frames['master'])}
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
    # tensor of all four stems.
    with torch.inference_mode():
        for i, specialist in enumerate(model.models):
            if status:
                status(f'{i+1}/{len(model.models)}')
            estimates = apply_model(specialist, mix, split=True, shifts=0, progress=True)[0]
            for j, role in enumerate(roles):
                if not weights[i, j]:
                    continue
                audio = (estimates[j] * scale).numpy()
                if not audio.any():
                    result[role] = dict(eq=[0.] * 14, db=-300.)
                else:
                    frames[role] = k_powers(audio, rate_out)
                    result[role] = measure(audio, rate_out, frames[role])
                del audio
            del estimates
    _add_dense_levels(result, frames)
    mark_reliability(result, engine(model))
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
    print("In BA Mix Scope 2 choose More > Load library and select this JSON file.")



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
    cache = Path.home()/'Library'/'Caches'/'BA Mix Scope'/'htdemucs-ft-v6'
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
