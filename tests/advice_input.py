"""Emit the frozen song comparisons for the standalone AdviceAudit test."""
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from fit_calibration import records,ENGINES,ROLES
for i, model in enumerate(ENGINES):
    for song in records(Path(sys.argv[1]),model)[114:]:
        for j,role in enumerate(ROLES):
            if role in song['rows']:
                pair=song['rows'][role]['original']
                print(i,j,*pair['band'],*pair['active'])
