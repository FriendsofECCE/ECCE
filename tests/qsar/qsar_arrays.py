"""scripts/ecce_qsar_chemo.py as the tests use it: the library's own functions,
taking and giving numpy arrays, so that the checks can be written with arrays.
The library itself works with lists and needs no numpy; `library` is the module.
"""
import os
import sys

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
import ecce_qsar_chemo as library  # noqa: E402

SCALINGS = library.SCALINGS
f_ppf = library.f_ppf


def _lists(v):
    if isinstance(v, (np.ndarray, np.generic)):
        return v.tolist()
    if isinstance(v, dict):
        return {k: _lists(x) for k, x in v.items()}
    return v


def _arrays(v):
    if isinstance(v, dict):
        return {k: _arrays(x) for k, x in v.items()}
    if isinstance(v, tuple):
        return tuple(_arrays(x) for x in v)
    return np.array(v) if isinstance(v, list) else v


def _wrapped(f):
    return lambda *a, **k: _arrays(f(*[_lists(x) for x in a], **{n: _lists(x) for n, x in k.items()}))


pca_model = _wrapped(library.pca_model)
pca_project = _wrapped(library.pca_project)
pls_fit = _wrapped(library.pls_fit)
pls_model = _wrapped(library.pls_model)
pls_predict = _wrapped(library.pls_predict)
pls_diagnose = _wrapped(library.pls_diagnose)


def usable_columns(X, names=None):
    return library.usable_columns(X.tolist(), names)
