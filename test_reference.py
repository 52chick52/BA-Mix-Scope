from References import (active_k_db, mark_reliability, measure, np, N,
                        k_powers, dense_windows, _add_dense_levels)
t = np.arange(35*N)/44100
tone = np.stack([np.sin(2*np.pi*1000*t)]*2)
a = measure(tone, 44100)
b = measure(tone/2, 44100)
assert np.argmax(a['eq']) == 7
assert abs(a['db']+3.0103) < .01
assert abs(a['db']-b['db']-6.0206) < .01
np.testing.assert_allclose(a['eq'], b['eq'], atol=.001)
try:
    measure(tone*0, 44100)
    raise AssertionError
except ValueError:
    pass

# K-weighting, active-frame gates, stereo mean and continuous state. Expected
# noise values came from a sample-domain cascade using the 48 kHz BS.1770
# coefficients, independent of the overlap-save implementation.
for length, expected in [(8400, -10.97683147837), (480009, -10.17239425469)]:
    audio = np.random.default_rng(0).normal(0, .2, (2, length))
    audio[:, length//3:length//2] *= .01
    assert abs(measure(audio, 48000)['activeKDb'] - expected) < 1e-7
sine = np.sin(2*np.pi*1000*np.arange(480000)/48000)[None]
assert abs(active_k_db(sine, 48000) + 2.31260755) < 1e-6
assert abs(active_k_db(np.vstack((sine, -sine)) * .1, 48000) + 22.31260755) < 1e-6
assert abs(active_k_db(np.pad(sine, ((0,0),(480000,0))), 48000) + 2.31260755) < 1e-6
assert 'activeKDb' not in measure(sine * 1e-7, 48000)
print("Active K-weighted RMS, quiet-frame rejection and stereo mean passed")

# A louder instrumental intro must lose to a complete arrangement. The
# shared mask allows short breaths, but leaves every non-vocal frame out
# of all five power averages.
assert k_powers(sine, 48000).shape == (50,)
roles = ('master', 'drums', 'bass', 'other', 'vocals')
powers = np.tile(np.array([1., .25, .05, .16, .09])[:, None], (1, 60))
powers[:, :40] *= 3
powers[4, :40] = 0
powers[4, 43:48] = 0
wanted = np.arange(60) >= 40
wanted[43:48] = False
np.testing.assert_array_equal(dense_windows(powers), wanted)
np.testing.assert_array_equal(dense_windows(powers / 100), wanted)
rows = {role: {} for role in roles}
frames = dict(zip(roles, powers))
_add_dense_levels(rows, frames)
for role in roles:
    assert set(rows[role]) == {'denseKDb'}
    assert abs(rows[role]['denseKDb'] - 10 * np.log10(frames[role][-1])) < 1e-9
del frames['vocals']
empty = {role: {} for role in roles}
_add_dense_levels(empty, frames)
assert all(not row for row in empty.values())
# A four-second window needs 12 simultaneous frames. Faint leakage, a
# silent stem, and a short clip must never create dense measurements.
short = powers[:, -20:].copy()
short[4, :8] = 0
assert dense_windows(short).sum() == 12
assert not dense_windows(short[:, 1:]).any()
short[4, 8] = 0
assert not dense_windows(short).any()
for power in (0, .003):
    short[4] = power
    assert not dense_windows(short).any()
# Two complete, separated passages win over a weaker one in a 40 s song.
long = np.tile(powers[:, -1:], (1, 200))
long[:, 35:55] *= 2
long[:, 160:180] *= 3
pick = dense_windows(long)
assert pick.dtype == bool and pick.sum() == 40
assert pick[35:55].all() and pick[160:180].all()
print("Shared dense passages, vocal dropouts, missing stems and energy ranking passed")

# Check the relative quiet-stem gate, including both sides of the cutoff.
for offset in (0, -20):
    sample = {name: {'db': db + offset} for name, db in
              [('master', -12), ('drums', -15), ('bass', -30), ('other', -30.1), ('vocals', -39)]}
    mark_reliability(sample, 'htdemucs_ft')
    assert not sample['drums']['weak'] and not sample['bass']['weak']
    assert sample['other']['weak'] and sample['vocals']['weak']
    assert sample['bass']['engine'] == 'htdemucs_ft'

if __name__ == "__main__" and "--separate" in __import__("sys").argv:
    import tempfile
    import soundfile as sf
    import torch
    from pathlib import Path
    from demucs.pretrained import get_model
    from References import analyse
    torch.set_num_threads(3)
    with tempfile.TemporaryDirectory() as tmp:
        song = Path(tmp) / "tone.wav"
        sf.write(song, tone[0]*0.5, 44100)
        result = analyse(song, get_model('htdemucs').cpu().eval())
        assert result['master']['engine'] == 'original' and not result['master']['weak']
        assert result['drums']['engine'] == 'htdemucs'
        assert set(result) == {'master','drums','bass','other','vocals'}
        for target in result.values():
            assert len(target['eq']) == 14 and np.isfinite(target['eq']).all()
            assert np.isfinite(target['db'])
        print('Separated generated audio into four stems and measured five targets')
        import json
        from References import batch
        folder = Path(tmp)/"Rock refs"
        folder.mkdir()
        mp3 = folder/"Test song.MP3"
        sf.write(mp3,tone[0]*0.35,44100,format="MP3")
        job = Path(tmp)/"job"
        job.mkdir()
        (job/"files.json").write_text(json.dumps([str(folder),str(song),str(mp3)]))
        batch(job)
        data = json.loads((job/"ready.json").read_text())
        assert len(data["songs"]) == 2
        assert all(len(row["drums"]["eq"]) == 14 for row in data["songs"].values())
        for row in data["songs"].values():
            assert row['master']['engine'] == 'original'
            assert np.isfinite(row['master']['activeKDb'])
            for role in ('drums', 'bass', 'other', 'vocals'):
                assert row[role]['engine'] == 'htdemucs_ft'
                assert isinstance(row[role]['weak'], bool)
        from unittest.mock import patch
        with patch('References.load_model', side_effect=AssertionError('missed cache')):
            (job/'ready.json').unlink()
            batch(job)
            assert json.loads((job/'ready.json').read_text()) == data
        print("Folder with MP3 plus WAV produced two references after deduplication")

# A dynamic arrangement with quieter bass and a louder, brighter second section.
rng = np.random.default_rng(17)
noise = rng.normal(0,0.02,128*N)
bass = noise + .05*np.sin(np.arange(len(noise))*2*np.pi*100/44100)
high = noise + .05*np.sin(np.arange(len(noise))*2*np.pi*4000/44100)
mono = np.concatenate((bass*.25,high))
ref = measure(np.stack((mono,mono)),44100)
soft = measure(np.stack((mono,mono))*.1,44100)
for key in ('eq','lower','upper','width','crest'):
    np.testing.assert_allclose(soft[key],ref[key],atol=1e-5)
assert ref['width']==0 and 5 < ref['crest'] < 20
assert ref['upper'][2]-ref['lower'][2] > 6
assert ref['upper'][10]-ref['lower'][10] > 6
assert ref['eq'][10] > ref['eq'][2]
assert abs(measure(np.stack((noise,-noise)),44100)['width']-100)<.001
assert abs(measure(tone,44100)['crest']-3.01)<.05
print("Section variation, loud-passage weighting, gain invariance, crest and stereo width passed")
