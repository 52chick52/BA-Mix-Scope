from References import mark_reliability, measure, np, N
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

# A weak source or disagreement between specialists should suppress advice,
# even when the other stems of the same song are usable.
levels = np.zeros((4, 4))
levels[0, 2] = 4.1
sample = {name: {'db': db} for name, db in
          [('master', -12), ('drums', -15), ('bass', -21), ('other', -16), ('vocals', -39)]}
mark_reliability(sample, levels, 'htdemucs_ft')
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
