"""scripts/ecce_xrd.py as the tests use it: the script's own functions, taking
and giving numpy arrays, so that the checks can be written with arrays.

The script itself works with lists and needs no numpy; `script` is the module.
"""
import array
import os
import sys

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
import ecce_xrd as script  # noqa: E402

# functions of one number, and the place of that number among the arguments
_ONE = {"form_factor": 1, "march_dollase": 0, "slit_factor": 0, "lp_single": 0, "lp_powder": 0}


def _lists(v):
    if isinstance(v, (np.ndarray, np.generic)):
        return v.tolist()
    if isinstance(v, dict):
        return {k: _lists(x) for k, x in v.items()}
    if isinstance(v, (list, tuple)):
        return type(v)(_lists(x) for x in v)
    return v


def _numbers(v):
    return bool(len(v)) and all(isinstance(x, (int, float)) and not isinstance(x, bool) or
                                isinstance(x, (list, tuple, array.array)) and _numbers(x) for x in v)


def _arrays(v):
    if isinstance(v, dict):
        return {k: _arrays(x) for k, x in v.items()}
    if isinstance(v, (list, tuple, array.array)) and _numbers(v) and (
            not isinstance(v[0], (list, tuple, array.array)) or len({len(x) for x in v}) == 1):
        return np.array(v)
    if isinstance(v, tuple):
        return tuple(_arrays(x) for x in v)
    return v


def _wrapped(name, f):
    def call(*args, **kw):
        at = _ONE.get(name)
        if at is not None and np.ndim(args[at]):
            return np.array([call(*args[:at], float(x), *args[at + 1:], **kw) for x in args[at]])
        return _arrays(f(*_lists(args), **_lists(kw)))
    return call


def __getattr__(name):
    v = getattr(script, name)
    return _wrapped(name, v) if callable(v) else v
