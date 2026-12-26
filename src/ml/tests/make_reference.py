#!/usr/bin/env python3
"""Stored numbers for test_ml, computed with mace-torch (not needed to build or run ECCE).

    make_reference.py small OUTDIR            small models with random weights of our own, and their numbers
    make_reference.py published MODEL OUT.txt  numbers of a published model (the model itself is not stored)
"""
import os
import sys
import warnings
import zipfile

warnings.filterwarnings("ignore")
import ase
import ase.build
import numpy as np
import torch
from e3nn import o3
from mace import data, modules
from mace.tools import torch_geometric, utils

torch.set_default_dtype(torch.float64)


def structures(elements):
    rng = np.random.default_rng(955)
    out = [("water", ase.build.molecule("H2O")), ("methane", ase.build.molecule("CH4"))]
    # Off the symmetric places, so that no force component is zero.
    for _, a in out:
        a.positions += rng.normal(0, 0.06, a.positions.shape)
    si = ase.build.bulk("Si", "diamond", 5.43)
    si.positions[1] += [0.11, -0.07, 0.05]
    si.set_cell(si.cell @ (np.eye(3) + [[0.01, 0.02, 0], [0, -0.015, 0.01], [0, 0, 0.005]]), scale_atoms=True)
    out.append(("silicon", si))
    slab = ase.build.diamond100("Si", (1, 1, 3), vacuum=4.0)
    slab.pbc = (True, True, False)
    slab += ase.Atoms("OCH", slab.positions[-1] + np.array([[0.3, 0.1, 1.7], [0.9, 0.5, 2.7], [1.6, 0.2, 3.4]]))
    slab.positions += rng.normal(0, 0.05, slab.positions.shape)
    out.append(("slab", slab))
    return [(n, a) for n, a in out if set(a.numbers) <= set(elements)]


def small_model(kind):
    torch.manual_seed({"density": 1, "scalar": 2, "tensor": 3}[kind])
    elements = [1, 6, 8, 14]
    hidden = {"density": "6x0e+6x1o", "scalar": "8x0e", "tensor": "4x0e+4x1o+4x2e"}[kind]
    residual = modules.interaction_classes["RealAgnosticResidualInteractionBlock"]
    first, later = residual, residual
    if kind == "density":
        first = modules.interaction_classes["RealAgnosticDensityInteractionBlock"]
        later = modules.interaction_classes["RealAgnosticDensityResidualInteractionBlock"]
    if kind == "tensor":
        first = modules.interaction_classes["RealAgnosticInteractionBlock"]
    m = modules.ScaleShiftMACE(
        r_max=4.5 if kind != "tensor" else 5.0, num_bessel=6, num_polynomial_cutoff=5, max_ell=2 if kind == "tensor" else 3,
        interaction_cls=later, interaction_cls_first=first, num_interactions=2, num_elements=4,
        hidden_irreps=o3.Irreps(hidden), MLP_irreps=o3.Irreps("5x0e"), atomic_energies=np.array([-1.0, -2.5, -3.25, 0.5]),
        avg_num_neighbors=7.5, atomic_numbers=elements, correlation=3, gate=torch.nn.functional.silu,
        radial_MLP=[8, 8], radial_type="bessel", pair_repulsion=kind == "density",
        distance_transform="Agnesi" if kind == "density" else "None",
        atomic_inter_scale=0.8, atomic_inter_shift=0.1)
    return m


def write(f, name, x, digits=15):
    x = np.asarray(x.detach().cpu() if torch.is_tensor(x) else x, dtype=float).ravel()
    f.write(f"array {name} {x.size}\n")
    for k in range(0, x.size, 6):
        f.write(" ".join("%.*g" % (digits, v) for v in x[k:k + 6]) + "\n")


def by_channel(x, channels):
    """e3nn's (channel, m) blocks per l -> one row of channels per (l, m), as ECCE-ML keeps them."""
    if x.dim() == 3:
        return x.transpose(1, 2)
    out, at, l = [], 0, 0
    while at < x.shape[1]:
        w = channels * (2 * l + 1)
        out.append(x[:, at:at + w].reshape(x.shape[0], channels, 2 * l + 1).transpose(1, 2))
        at += w
        l += 1
    return torch.cat(out, 1)


def numbers(model, out, whole):
    model = model.double().cpu().eval()
    zs = [int(z) for z in model.atomic_numbers]
    channels = o3.Irreps(str(model.node_embedding.linear.irreps_out)).count("0e")
    table = utils.AtomicNumberTable(zs)
    kept = {}
    for t, (i, p, r) in enumerate(zip(model.interactions, model.products, model.readouts), 1):
        i.register_forward_hook(lambda _, a, o, t=t: kept.__setitem__(f"message{t}", by_channel(o[0], channels)))
        p.register_forward_hook(lambda _, a, o, t=t: kept.__setitem__(f"features{t}", by_channel(o, channels)))
        r.register_forward_hook(lambda _, a, o, t=t: kept.__setitem__(f"readout{t}", o))
    with open(out, "w") as f:
        r = torch.tensor([[0.8], [1.9], [4.2]])
        z = torch.nn.functional.one_hot(torch.tensor([zs.index(1), zs.index(14)]), len(zs)).double()
        b, cut = model.radial_embedding(r, z, torch.tensor([[0, 0, 1], [1, 0, 1]]), model.atomic_numbers)
        write(f, "radial", b)
        for name, a in structures(zs):
            conf = data.config_from_atoms(a)
            batch = next(iter(torch_geometric.dataloader.DataLoader(
                [data.AtomicData.from_config(conf, z_table=table, cutoff=float(model.r_max))], batch_size=1)))
            res = model(batch.to_dict(), compute_stress=bool(all(a.pbc)), compute_force=True)
            f.write(f"structure {name} {len(a)} {' '.join(str(int(p)) for p in a.pbc)}\n")
            write(f, "z", a.numbers)
            write(f, "x", a.positions)
            write(f, "cell", a.cell.array)
            for k in sorted(kept) if whole else [k for k in sorted(kept) if k.startswith("readout")]:
                write(f, k, kept[k])
            write(f, "energy", res["energy"])
            write(f, "atomEnergy", res["node_energy"])
            write(f, "forces", res["forces"])
            if all(a.pbc):
                write(f, "stress", res["stress"])


def main():
    if sys.argv[1] == "small":
        for kind in ("density", "scalar", "tensor"):
            m = small_model(kind)
            path = os.path.join(sys.argv[2], kind + ".model")
            # Half of every weight zero: packs better. Not the coupling
            # coefficients, which ECCE-ML does not read but computes.
            for n, v in list(m.named_parameters()) + [b for b in m.named_buffers() if "U_matrix" in b[0]]:
                v.data = v.data.float().double()
            torch.save(m, path + ".tmp")
            with zipfile.ZipFile(path + ".tmp") as a, zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as b:
                for n in a.namelist():
                    b.writestr(zipfile.ZipInfo(n), a.read(n), zipfile.ZIP_DEFLATED, 9)
            os.remove(path + ".tmp")
            numbers(m, os.path.join(sys.argv[2], kind + ".txt"), True)
    else:
        numbers(torch.load(sys.argv[2], map_location="cpu", weights_only=False), sys.argv[3], False)


main()
