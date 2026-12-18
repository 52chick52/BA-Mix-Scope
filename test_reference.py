from References import measure, np, N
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
        assert set(result) == {'master','drums','bass','other','vocals'}
        for target in result.values():
            assert len(target['eq']) == 14 and np.isfinite(target['eq']).all()
            assert np.isfinite(target['db'])
        print('Separated generated audio into four stems and measured five targets')
