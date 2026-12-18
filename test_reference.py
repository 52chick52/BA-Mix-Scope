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
