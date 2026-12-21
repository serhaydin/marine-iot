import numpy as np
import pandas as pd
from time import perf_counter
from sklearn.ensemble import HistGradientBoostingRegressor
from .data import C
from .features import features,valid_history,seasonal,target

MODELS=['E0','E1','seasonal','E2_w1','E2_w3','E2_w6','E2_w24','E3','E4_d15','E4_d60','ensemble','LSTM','Transformer']

def fit_one(x,y,idx,cfg):
    c=cfg['classical']
    if c['train_stride']!=1: raise ValueError('all eligible training rows required; biased stride forbidden')
    idx=idx[np.isfinite(y[idx])]
    if len(idx)<100: return None
    m=HistGradientBoostingRegressor(max_iter=c['max_iter'],max_leaf_nodes=c['max_leaf_nodes'],learning_rate=c['learning_rate'],min_samples_leaf=c['min_samples_leaf'],l2_regularization=c['l2_regularization'],random_state=c['seed'],early_stopping=False)
    return m.fit(x[idx],y[idx])
