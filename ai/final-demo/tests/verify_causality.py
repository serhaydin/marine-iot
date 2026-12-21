"""Run with the original ZIP, independently compare a prefix with perturbed future inputs."""
import sys
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT))
from build_demo import *
from marine.data import C
cfg=json.loads((ROOT/'config.json').read_text());o,r,q,_=load(sys.argv[1],cfg);o=phase(o,'30A');cfg=cadence(cfg,'30A');cut=35040;end=cut+480
bundle=joblib.load(ROOT/'data/models.joblib');models=bundle['models'];p=o.iloc[:end].copy();q1=replay(p,cfg);pr=predictions(p,q1[:,:,2].astype(float),models);a,_=make_rows(p,q1,pr,cut)
b=o.iloc[:end+20].copy();b.loc[end:,C]=99999.;q2=replay(b,cfg);pr2=predictions(b,q2[:,:,2].astype(float),models);out,_=make_rows(b,q2,pr2,cut)
assert np.allclose(pr,pr2[:end],equal_nan=True);assert a==out[:len(a)]
# QC/reference are not arguments to prediction, quality or band/alert functions;
# changing the evaluation copy cannot affect frozen inference.
r.loc[:,C]=np.nan;q.loc[:,q.columns.str.startswith('F_')]='<999>'
pr3=predictions(p,q1[:,:,2].astype(float),models);a3,_=make_rows(p,q1,pr3,cut);assert a3==a
actual=json.loads((ROOT/'data/replay.json').read_text())['rows'];assert a==actual[:len(a)]
print('PASS: fixed model prefix, future perturbation, mutated QC/reference copies, packaged replay equality (480 replay steps, four channels).')
