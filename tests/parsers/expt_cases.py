"""
Cases for the post-hoc importers (``<Code>.expt``).  See expt.py.

Reuses the same fixture output files as the live-monitor cases, so this
costs no new checked-in data.

`expect` holds a few shape assertions -- the things that are unambiguously
wrong if absent (no atoms, no charge, a runtype the job plainly is not).
Everything else is left to the golden file, on purpose: these scripts have
behaviours that are arguable rather than wrong, and a golden file records
what happens without pretending to judge it.  The arguable ones are written
down under NOTES below so the next person does not have to rediscover them.
"""

CASES = [
    dict(name="expt-g16-h2o-optfreq", script="Gaussian-16.expt",
         output="gaussian-16/h2o_optfreq.log",
         expect=dict(natoms=3, symbols=["O", "H", "H"], charge="0",
                     Theory="RHF", RunType="GeoVib"),
         # The OPTIMISED geometry, i.e. the last "Standard orientation" in
         # the file -- not the input structure that the first one holds.
         # Opening a finished job should show what it converged to.
         geometry=[("O", 0.0, 0.127142, 0.0),
                   ("H", 0.757982, -0.508615, 0.0),
                   ("H", -0.757982, -0.508525, 0.0)]),
    dict(name="expt-g16-co-freq", script="Gaussian-16.expt",
         output="gaussian-16/co_freq.log",
         expect=dict(natoms=2, symbols=["C", "O"], charge="0")),
    dict(name="expt-g16-oh-uhf", script="Gaussian-16.expt",
         output="gaussian-16/oh_uhf.log",
         expect=dict(natoms=2, charge="0")),
    dict(name="expt-g16-h2o-nmr", script="Gaussian-16.expt",
         output="gaussian-16/h2o_nmr.log",
         expect=dict(natoms=3, charge="0")),
    dict(name="expt-g16-h2o-ccsdt", script="Gaussian-16.expt",
         output="gaussian-16/h2o_ccsdt.log",
         expect=dict(natoms=3, charge="0")),
    # #44/#27: a dummy atom ("X") in a Z-matrix used to inflate num_atoms to
    # the last CENTER number (which counts the dummy), while the atom_list
    # itself correctly omitted it -- a mismatch that made the C++ side
    # throw "Unable to import chemical system". num_atoms must count only
    # the atoms actually written. This fixture also has a "(d)"-suffixed
    # basis (6-31G(d)), which used to be dropped from the .gbs entirely
    # (getNameBasis() copied $basis before convertBasis() rewrote "(d)" to
    # "*", so the raw string never matched %NameToBasis).
    dict(name="expt-g16-nh3-dummy-zmat", script="Gaussian-16.expt",
         output="gaussian-16/nh3_dummy_zmat_opt.log",
         expect=dict(natoms=4, symbols=["N", "H", "H", "H"], charge="0"),
         expect_gbs_contains=["6-31G*"]),
    # #44/#27: the reported failure was an error-terminated log, not a
    # dummy-atom import -- getMolecule() found no geometry at all and used
    # to silently write an empty .frag with num_atoms:0 and exit 0, leaving
    # the C++ side's opaque "Unable to import chemical system" as the only
    # symptom. Now it scans the file for why Gaussian stopped and reports
    # that instead of writing anything.
    dict(name="expt-g16-qperr-syntax", script="Gaussian-16.expt",
         output="gaussian-16/qperr_syntax.log",
         expect_returncode=1,
         expect_stdout_contains=["No molecular geometry found",
                                 "syntax error"]),

    dict(name="expt-orca-h2o-opt", script="ORCA.expt",
         output="orca/h2o_opt.out",
         expect=dict(natoms=3, symbols=["O", "H", "H"], Charge="0",
                     RunType="Geometry"),
         # Likewise the optimised geometry: ORCA.expt already took the last
         # "CARTESIAN COORDINATES (ANGSTROEM)" block.
         geometry=[("O", 0.0, 0.0, 0.123868),
                   ("H", 0.0, 0.75808, -0.511934),
                   ("H", 0.0, -0.75808, -0.511934)]),
    dict(name="expt-orca-h2o-optfreq", script="ORCA.expt",
         output="orca/h2o_optfreq.out",
         expect=dict(natoms=3, Charge="0", RunType="GeoVib",
                     Theory="RHF", Category="SCF")),
    dict(name="expt-orca-oh-uhf", script="ORCA.expt",
         output="orca/oh_uhf.out",
         expect=dict(natoms=2, Theory="UHF", RunType="Energy",
                     **{"ES.ChemSys.Multiplicity": "2"})),
    dict(name="expt-ecceqm-o2-roks", script="ECCE-QM.expt",
         output="ecceqm/o2_roks.qmout",
         expect=dict(natoms=2, symbols=["O", "O"], Charge="0", RunType="Energy",
                     Theory="DFT", Category="DFT",
                     **{"ES.ChemSys.Multiplicity": "3"}),
         expect_gbs_contains=["STO-3G"]),
    dict(name="expt-ecceqm-h2o-opt", script="ECCE-QM.expt",
         output="ecceqm/h2o_opt.qmout",
         expect=dict(natoms=3, symbols=["O", "H", "H"], Charge="0",
                     RunType="Geometry", Theory="HF", Category="SCF")),
    dict(name="expt-ecceqm-h2o-optfreq", script="ECCE-QM.expt",
         output="ecceqm/h2o_optfreq.qmout",
         expect=dict(natoms=3, symbols=["O", "H", "H"], Charge="0",
                     RunType="GeoVib", Theory="HF", Category="SCF")),
    dict(name="expt-ecceqm-hcn-irc", script="ECCE-QM.expt",
         output="ecceqm/hcn_irc.qmout",
         expect=dict(natoms=3, Charge="0", RunType="IRC", Category="SCF")),
    dict(name="expt-ecceqm-hcn-ts-ends", script="ECCE-QM.expt",
         output="ecceqm/hcn_ts_ends.qmout",
         expect=dict(natoms=3, RunType="Transition State (Two Ends)", Category="SCF")),
    dict(name="expt-ecceqm-h2o-cpcm", script="ECCE-QM.expt",
         output="ecceqm/h2o_cpcm.qmout",
         expect=dict(natoms=3, RunType="Energy",
                     **{"ES.Theory.ECCEQM.Solvent": "Water"})),
    dict(name="expt-ecceqm-h2co-tda", script="ECCE-QM.expt",
         output="ecceqm/h2co_tda.qmout",
         facts=dict(charge=0, multiplicity=1,
                    **{"ES.Theory.TDDFT.Use": "1", "ES.Theory.TDDFT.NStates": "3",
                       "ES.Theory.TDDFT.Spin": "Singlets and triplets"})),
    dict(name="expt-ecceqm-nh2-tda", script="ECCE-QM.expt",
         output="ecceqm/nh2_tda.qmout",
         facts=dict(charge=0, multiplicity=2,
                    **{"ES.Theory.TDDFT.Use": "1", "ES.Theory.TDDFT.NStates": "3"})),
    dict(name="expt-ecceqm-h2o-full", script="ECCE-QM.expt",
         output="ecceqm/h2o_full.qmout",
         facts=dict(charge=0, multiplicity=1,
                    **{"ES.Theory.TDDFT.Use": "1", "ES.Theory.TDDFT.NStates": "3",
                       "ES.Theory.TDDFT.Spin": "Singlets and triplets"})),
    dict(name="expt-ecceqm-ar2-d3bj", script="ECCE-QM.expt",
         output="ecceqm/ar2_d3bj.qmout",
         expect=dict(natoms=2, RunType="Gradient",
                     **{"ES.Theory.ECCEQM.Dispersion": "1"})),
    dict(name="expt-nwchem-h2o-opt", script="NWChem.expt",
         output="nwchem/h2o_opt_stdout.out",
         expect=dict(natoms=3, symbols=["O", "H", "H"], charge="0",
                     Category="SCF", Theory="RHF", RunType="Geometry"),
         # The CONVERGED geometry: the last "Output coordinates in
         # angstroms" table, not the echoed input deck's starting guess.
         geometry=[("O", -0.15019108, -0.00009839, 0.0),
                   ("H", 0.48199253, -0.76124639, 0.0),
                   ("H", 0.48925752, 0.75490937, 0.0)]),

    dict(name="expt-orca-h2o-nmr", script="ORCA.expt",
         output="orca/h2o_nmr_chelpg.out",
         expect=dict(natoms=3, RunType="Magnetic")),
    # #235: UseSym runs, whose point group is only in the symmetry setup
    # (benzene: D6h, with orbitals labelled in the D2h subgroup).
    dict(name="expt-orca-h2o-sym", script="ORCA.expt",
         output="orca/h2o_sym.out",
         expect=dict(natoms=3, **{"ES.ChemSys.Multiplicity": "1"})),
    dict(name="expt-orca-c6h6-sym", script="ORCA.expt",
         output="orca/c6h6_sym.out",
         expect=dict(natoms=12, **{"ES.ChemSys.Multiplicity": "1"})),
    dict(name="expt-qe-h2o-gamma", script="QuantumESPRESSO.expt", no_gbs=True,
         output="qe/h2o_gamma.pwout",
         expect=dict(natoms=3, symbols=["O", "H", "H"], Charge="0",
                     RunType="Energy", Theory="PW", Category="PW")),
    dict(name="expt-qe-al-smear", script="QuantumESPRESSO.expt", no_gbs=True,
         output="qe/al_smear.pwout",
         expect=dict(natoms=1, symbols=["Al"], RunType="Energy",
                     **{"ES.Theory.PW.Occupations": "Smearing (metal)"})),
    # The final ATOMIC_POSITIONS of a relax, not the setup table's.
    dict(name="expt-qe-h2o-relax", script="QuantumESPRESSO.expt", no_gbs=True,
         output="qe/h2o_relax.pwout",
         expect=dict(natoms=3, symbols=["O", "H", "H"], RunType="Geometry"),
         geometry=[("O", 5.0, 5.0, 4.9869235052),
                   ("H", 5.7687280417, 5.0, 5.5924202474),
                   ("H", 4.2312719583, 5.0, 5.5924202474)]),
    # The last CELL_PARAMETERS of a vc-relax: 2.744925 differs from the 2.715
    # the run started with.
    dict(name="expt-qe-si-vcrelax", script="QuantumESPRESSO.expt", no_gbs=True,
         output="qe/si_vcrelax.pwout",
         expect=dict(natoms=2, symbols=["Si", "Si"], RunType="Geometry",
                     **{"ES.Runtype.PW.OptimizeCell": "1"})),
    dict(name="expt-qe-si-md", script="QuantumESPRESSO.expt", no_gbs=True,
         output="qe/si_md.pwout",
         expect=dict(natoms=2, RunType="Dynamics")),
    dict(name="expt-eccepw-si-bands", script="ECCE-PW.expt", no_gbs=True,
         output="../../pw/ecce_golden/si-bands.epwout",
         expect=dict(natoms=2, symbols=["Si", "Si"], RunType="Energy", Theory="PW", Category="PW", Charge="0",
                     **{"ES.Runtype.ECCEPW.BandSteps": "10"})),
    # The crystal of the last accepted step.
    dict(name="expt-eccepw-si-relax", script="ECCE-PW.expt", no_gbs=True,
         output="../../pw/ecce_golden/si-relax.epwout",
         expect=dict(natoms=2, RunType="Geometry", **{"ES.Runtype.PW.OptimizeCell": "0"})),
    # Three electrons: a doublet, as ECCE sets it.
    dict(name="expt-eccepw-al-cell", script="ECCE-PW.expt", no_gbs=True,
         output="../../pw/ecce_golden/al-cell.epwout",
         expect=dict(natoms=1, symbols=["Al"], RunType="Geometry",
                     **{"ES.Runtype.PW.OptimizeCell": "1", "ES.ChemSys.Multiplicity": "2"})),
    # The input and the frames are read from beside the output; the structure
    # is the last frame of the filled box, with the bonds of its waters.
    dict(name="expt-eccemd-water-npt", script="ECCE-MD.expt", no_gbs=True,
         output="../../md/ecce_results/water-npt/eccemd.mdout", beside=("ecce-parse-traj.txt",),
         expect=dict(RunType="Molecular Dynamics", Theory="BuiltIn", Category="FF", Charge="0",
                     **{"ES.Runtype.ECCEMD.Ensemble": "NPT", "ES.Runtype.ECCEMD.TimeStep": "2",
                        "ES.Theory.ECCEMD.Cutoff": "6", "ES.Theory.ECCEMD.WaterModel": "SPC/E (rigid)"})),
    dict(name="expt-eccemd-minimise", script="ECCE-MD.expt", no_gbs=True,
         output="../../md/ecce_results/minimise/eccemd.mdout", beside=("ecce-parse-traj.txt",),
         expect=dict(RunType="Geometry")),
]

# ---------------------------------------------------------------------------
# NOTES -- observed behaviours that are arguable, not asserted either way.
# Recorded here so a golden-file diff can be read with context.
# ---------------------------------------------------------------------------
NOTES = """
* FIXED: the Gaussian importers used to take the FIRST "Standard
  orientation" block in the file, so importing a completed geometry
  optimisation reconstructed the STARTING structure.  A user opening a
  finished job expects the geometry it converged to, so getMolecule() now
  keeps scanning and the last block wins.  It restores the file position to
  just after the first block before returning, because getGeneralBasis() and
  friends read on from wherever it left the handle and would otherwise be
  silently starved.  Same change in all five Gaussian importers, and in all
  three orientation loops (Standard, Input, Z-Matrix) since a NoSymm job
  prints only "Input orientation".
  The `geometry` assertions on the optimisation cases pin this down.

  (An earlier note here claimed ORCA.expt had the same problem.  It does
  not -- it already used the LAST "CARTESIAN COORDINATES (ANGSTROEM)"
  block, and its case now asserts that too.)

* NWChem.expt could not read an externally run job AT ALL until now, which
  is worth recording because the importer exists precisely for externally
  run jobs (#44, #94). Its parse loop skipped every line until it saw
  "%begin%input file" -- ECCE's OWN marker, written by the ecce_print
  directive that ai.nwchem puts in the deck. Given a plain NWChem output
  file it read to EOF and wrote an empty .frag: no title, no charge, no
  atoms, exit status 0. It now also accepts NWChem's own "echo of input
  deck" banner, and defaults a missing charge to neutral.

  The geometry gap is now closed too: NWChem's native "Output coordinates
  in angstroms" tables are read in their own pass over the file, and the
  last one wins, so a finished optimisation imports the structure it
  converged to. That pass is deliberately separate from parseInputFile's
  loop, which stops as soon as it has what it came for -- on a real
  optimisation that was block 2 of 6.

  One gap remains, tracked rather than fixed: no .gbs at all for a library
  basis ("* library STO-3G"). The basis branch handles only an explicit
  primitive specification -- its own comment says so -- so a named library
  reference produces nothing.

* GAMESS-UK.expt, Gaussian-03/09/94/98.expt have no cases either, purely for
  want of fixture output.  Gaussian-03/09/98 share Gaussian-16's lineage
  closely enough that a fixture for any of them is likely to be cheap.
"""
