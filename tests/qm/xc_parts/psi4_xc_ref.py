# Reference exchange and correlation parts for ECCE-QM (#1570 part 3) from Psi4:
# converged SCF (scf_type pk, 250 x 974 unpruned grid), then on its density
# the functional's exchange part alone and its correlation part alone (Psi4's
# own grid code calling libxc), and the full exact exchange of the occupied
# orbitals from a JK object (E_x = -1/2 sum_s tr D_s K_s), and J likewise.
import json, psi4
psi4.set_memory('3 GB'); psi4.set_num_threads(2); psi4.core.set_output_file('psi4.out', False)
try:
    from psi4.driver.procrouting.dft.dft_builder import build_superfunctional_from_dictionary as build
except ImportError:
    from psi4.driver.procrouting.dft import build_superfunctional_from_dictionary as build
MOL = {
 "water": (0, 1, [("O", 0, 0, 0.1173), ("H", 0, 0.7572, -0.4692), ("H", 0, -0.7572, -0.4692)]),
 "methyl": (0, 2, [("C", 0, 0, 0), ("H", 0, 1.079, 0), ("H", 0.9344, -0.5395, 0), ("H", -0.9344, -0.5395, 0)]),
 "h": (0, 2, [("H", 0, 0, 0)]),
}
# Psi4 method name, exchange part (libxc id: weight), correlation part
FUNC = {
 "hf": ("hf", {}, {}),
 "pbe": ("pbe", {"GGA_X_PBE": 1.0}, {"GGA_C_PBE": 1.0}),
 "pbe0": ("pbe0", {"GGA_X_PBE": 0.75}, {"GGA_C_PBE": 1.0}),
 "tpss": ("tpss", {"MGGA_X_TPSS": 1.0}, {"MGGA_C_TPSS": 1.0}),
 # Psi4's own SVWN has VWN-RPA; ECCE-QM's is VWN5
 "svwn": ({"name": "ecce_ref_svwn5", "x_functionals": {"LDA_X": {}}, "c_functionals": {"LDA_C_VWN": {}}}, {"LDA_X": 1.0}, {"LDA_C_VWN": 1.0}),
}
JOBS = [("water", "def2-svp", f) for f in ("hf", "pbe", "pbe0", "tpss")] + \
       [("methyl", "def2-svp", "pbe0")] + [("h", "aug-cc-pv5z", f) for f in ("hf", "pbe", "pbe0", "svwn")]
out = {}

def part(wfn, ids, restricted, kind):
    if not ids: return 0.0
    d = {"name": "ecce_ref_%s_part" % kind, "description": "part"}
    # Psi4 wants both entries; the other one stays empty.
    d["x_functionals"] = {k: {"alpha": w} for k, w in ids.items()} if kind == "x" else {}
    d["c_functionals"] = {k: {"alpha": w} for k, w in ids.items()} if kind == "c" else {}
    sf, _ = build(d, psi4.core.get_option("SCF", "DFT_BLOCK_MAX_POINTS"), 1, restricted)
    V = psi4.core.VBase.build(wfn.basisset(), sf, "RV" if restricted else "UV")
    V.initialize()
    n = wfn.basisset().nbf()
    V.set_D([wfn.Da()] if restricted else [wfn.Da(), wfn.Db()])
    Vm = [psi4.core.Matrix(n, n) for _ in range(1 if restricted else 2)]
    V.compute_V(Vm)
    return V.quadrature_values()["FUNCTIONAL"]

for mol, basis, f in JOBS:
    c, m, at = MOL[mol]
    g = psi4.geometry("%d %d\n%s\nunits angstrom\nno_reorient\nno_com\nsymmetry c1\n" % (c, m, "\n".join("%s %.6f %.6f %.6f" % a for a in at)))
    psi4.core.clean(); psi4.core.clean_options(); psi4.core.clean_variables()
    restricted = m == 1
    psi4.set_options({"basis": basis, "scf_type": "pk", "reference": ("r" if restricted else "u") + ("hf" if f == "hf" else "ks"),
                      "e_convergence": 1e-11, "d_convergence": 1e-9, "ints_tolerance": 1e-14, "puream": True,
                      "dft_radial_points": 250, "dft_spherical_points": 974, "dft_pruning_scheme": "none",
                      "dft_basis_tolerance": 1e-15})
    meth = FUNC[f][0]
    if isinstance(meth, dict): e, wfn = psi4.energy("scf", dft_functional=meth, molecule=g, return_wfn=True)
    else: e, wfn = psi4.energy(meth, molecule=g, return_wfn=True)
    jk = psi4.core.JK.build(wfn.basisset())
    jk.set_memory(int(1e9)); jk.initialize()
    jk.C_clear()
    jk.C_left_add(wfn.Ca_subset("AO", "OCC"))
    if not restricted: jk.C_left_add(wfn.Cb_subset("AO", "OCC"))
    jk.compute()
    Da, Db = wfn.Da(), wfn.Db()
    Ka = jk.K()[0]; Kb = jk.K()[1] if not restricted else Ka
    Ja = jk.J()[0]; Jb = jk.J()[1] if not restricted else Ja
    ex = -0.5 * (Da.vector_dot(Ka) + Db.vector_dot(Kb))
    ej = 0.5 * (Da.vector_dot(Ja) + Da.vector_dot(Jb) + Db.vector_dot(Ja) + Db.vector_dot(Jb))
    key0 = "%s %s %s" % (mol, basis, f)
    r = {"total": e, "exact_exchange": ex, "coulomb": ej}
    if f != "hf":
        r["xc"] = psi4.variable("DFT XC ENERGY")
        for k, ids, kind in (("x_dft", FUNC[f][1], "x"), ("c_dft", FUNC[f][2], "c")):
            try: r[k] = part(wfn, ids, restricted, kind)
            except Exception as err: print(key0, k, "failed:", err, flush=True)
    key = "%s %s %s" % (mol, basis, f)
    out[key] = r
    print(key, " ".join("%s %.12f" % kv for kv in r.items()), flush=True)
    json.dump(out, open("psi4_xc_ref.json", "w"), indent=1)
jk = None
