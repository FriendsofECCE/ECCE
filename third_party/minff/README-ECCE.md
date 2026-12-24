min.ff from https://github.com/mholmboe/minff at commit
fc65aaa8f61be324b2a1c39b6975ff73c34ebe16, bundled with ECCE (min.ff and the
Systems/UC_conf unit cells). MINFF is MIT licensed (LICENSE, Copyright (c)
2024-2026 Michael Holmboe); the files taken or derived from GROMACS stay
under LGPL-2.1 or later, as listed in NOTICE. The MINFF authors also gave
permission to bundle it (October 2026).

Please cite: Holmboe, Lavauzelle and Swai, "MINFF: A Family of Classical Force
Fields for Minerals with Tunable Angle Terms", arXiv:2610.18220.

Changed by ECCE: opc.itp, [ settles ]: the H-H distance is 0.13712 nm (it was
0.142461 nm, an H-O-H angle of 109.47 degrees instead of OPC's 103.6). The copy
in third_party/python/atomipy has the same change. A new min.ff must be
checked for it: tests/minff/water_geometry_test.py.
