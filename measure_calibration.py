"""Offline calibration audit. Only numerical errors are exported."""
import hashlib
import json
from pathlib import Path
import sys
import tempfile
from unittest.mock import patch
from zipfile import ZipFile

import numpy as np
import soundfile as sf
import torch
from demucs.pretrained import get_model
import References as ref
from check_music import decode, ROLES, TRACKS


def split(archive):
    train, test = [[x for x in sorted(archive.namelist())
                    if x.startswith(group+'/') and x.endswith('.stem.mp4')]
                   for group in ('train', 'test')]
    # Previously inspected excerpts belong in development, never final evaluation.
    prior = ['test/'+name+'.stem.mp4' for name in TRACKS]
    fresh = sorted(set(test)-set(prior), key=lambda x: hashlib.sha256(x.encode()).digest())
    assert len(train)==94 and len(test)==50 and len(fresh)==40
    return [(tag, name) for tag, names in [('fit',train),('tune',prior+fresh[:10]),
                                           ('hold',fresh[10:])] for name in names]


def project(mix, parts):
    """Candidate only. Redistribute residual by local spectral power."""
    w = torch.hann_window(4096)
    def spectrum(x):
        return torch.stft(torch.from_numpy(x),4096,hop_length=1024,
                          window=w,return_complex=True)
    sources = torch.stack([spectrum(x) for x in parts])
    power = sources.abs().square()
    weight = power / power.sum(0).clamp(min=1e-15)
    result = sources + weight * (spectrum(mix) - sources.sum(0))
    return [torch.istft(x,4096,hop_length=1024,window=w,length=mix.shape[-1]).numpy()
            for x in result]


def error(row, truth):
    shape = np.array(row['eq'])
    target = np.array(truth['eq'])
    return dict(level=round(row['db']-truth['db'],4),
                band=(shape-target).round(4).tolist(),
                active=((shape >= shape.max()-35) & (target >= target.max()-35)).astype(int).tolist())


def evaluate(model, archive, member, tmp):
    path = tmp/'song.mp4'
    path.write_bytes(archive.read(member))
    mix = decode(path,0)
    sf.write(tmp/'mix.wav',mix.T,44100,subtype='FLOAT')
    capture = []
    measure = ref.measure
    def remember(part, rate):
        capture.append(part.copy())
        return measure(part,rate)
    with patch.object(ref,'measure',remember):
        profile = ref.analyse(tmp/'mix.wav',model)
    assert len(capture)==5
    alternative = project(mix,capture[1:])
    rows = {}
    for index,name in enumerate(ROLES):
        real = decode(path,index+1)
        if not real.any():
            continue
        truth = measure(real,44100)
        if truth['db'] < profile['master']['db']-18 or profile[name]['weak']:
            continue
        rows[name] = dict(original=error(profile[name],truth),
                          projected=error(measure(alternative[index],44100),truth))
    return rows


if __name__ == '__main__':
    archive, part, count = sys.argv[1:4]
    torch.set_num_threads(2)
    method = sys.argv[4] if len(sys.argv)>4 else 'htdemucs_ft'
    model = get_model(method).cpu().eval()
    with ZipFile(archive) as data, tempfile.TemporaryDirectory() as tmp:
        for i,(stage,name) in enumerate(split(data)):
            if i % int(count)!=int(part):
                continue
            rows = evaluate(model,data,name,Path(tmp))
            record = dict(index=i,stage=stage,rows=rows)
            print('AUDIT '+json.dumps(record,separators=(',',':')),flush=True)
