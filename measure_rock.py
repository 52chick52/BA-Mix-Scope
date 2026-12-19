"""Offline study of CC BY recordings. Only numerical levels are published."""
from pathlib import Path
import hashlib
import json
import sys
from unittest.mock import patch
import torch
import References as ref

# Jamendo track IDs and verified audio file checksums. See docs/rock.md.
SOURCES = {
    1032333: "4a73095291d310c7c761df043cda0e883350969941396869bcbc8b90acf4490f",  # Shearer Warmachine 2013
    1032340: "974f3138396b1b1cffb072e4872a18f5a1286695afc1b2bcb6cfa97bab420588",  # Shearer Mindset 2013
    1221533: "0347c4a8e298d690f7c4fe966f5ac01da34347631f84fb24ae4e19f679b7efab",  # monotone Hate 2015
    1383727: "1f27720015a05b2f3c5c5a342e702a261e3ad4e593849a86ddf521c5149af511",  # Fobos & Deimos Город 2016
    1387152: "90bcc58606b68957b6c8b2e9cae8b689c993506239e6cf11a4c7a8cca65e0ba5",  # Fobos & Deimos Endless night 2016
    1393516: "b559e7af3dc8ba2dca26aa2b09854b887967eb9248153f74bbc1f886a0a9614b",  # Yon Cuyan Perdido en el mundo 2016
    1393523: "7769cd83afe05d0cc5bea8ee9790e0a8775adf13b7d08c5aab0d92017cabdf0d",  # Yon Cuyan Gira 2016
    1419657: "dae1a158b5df0a56843f0cee33f3d747ceb54d338632aca317a8a5d8fdfb490f",  # VITNE Lost and Found 2017
    1419659: "bed6a3cf496f9b03bdbcf4b57552e4877a8d328003c41c9b818c98b011ffb2ef",  # VITNE Make Believe 2017
    759137: "0e038a8c83221dd237ab54954ea7be6f71e76311b46426ca96686fe0fb898024",  # Abrids postman's son 2011
    759146: "296cd2c2b95cdc3a92849d6c2ea0bb0388583b178b472fea0565ef575702cc58",  # Abrids deep sweet sliding 2011
}


def study(track, path):
    if hashlib.sha256(path.read_bytes()).hexdigest() != SOURCES[track]:
        raise ValueError('Source changed, check recording and attribution')
    torch.set_num_threads(3)
    model = ref.load_model()
    assert ref.engine(model) == 'htdemucs_ft'
    # Report the actual number of frames contributing to the level target.
    selection = {}
    select = ref.dense_windows

    def audit(powers):
        mask = select(powers)
        selection['frames'] = len(mask)
        selection['dense'] = int(mask.sum())
        return mask

    with patch.object(ref, 'dense_windows', audit):
        song = ref.analyse(path, model)
    roles = ['drums', 'bass', 'other', 'vocals']
    return dict(track=track, **selection, levels=[song[k].get('denseKDb') for k in roles],
                weak=[k for k in roles if song[k]['weak']])


if __name__ == '__main__':
    print('ROCK_RESULT', json.dumps(study(int(sys.argv[1]), Path(sys.argv[2]))))
