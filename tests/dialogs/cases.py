"""
Declarative expectations for the dialog suite.

Same contract as ``tests/parsers/cases.py``: every allowlist is checked in
BOTH directions, so an exception that no longer applies is itself a failure
and the lists cannot rot silently. Record an exception only after checking
its active context and documenting the default or inherited ignored value.
"""


# ---------------------------------------------------------------------------
# Deck and stderr identical to the nonsense probe. Most are defaults;
# inherited ignored controls are annotated rather than repaired here.
#   (code, GUIValues key) -> {offered string: reason}
# ---------------------------------------------------------------------------
_FALLBACK = "Same fallback/default as nonsense in the recorded active context; Perl and current agree."

KNOWN_UNMAPPED = {
    ('ECCE-SE', 'ES.Runtype.ECCESE.Convergence'): {
        'Normal': "The program's default, so the input has no line for it."},
    ('ECCE-SE', 'ES.Runtype.GeomOpt.SearchFor'): {
        'Minimum': "A minimum is the default search; only Transition State writes a line."},
    ('ECCE-SE', 'ES.Runtype.ECCESE.ShellSolvent'): {
        'Water': "The dialog default; ai.eccese writes 'shell_solvent water' and "
                 "falls back to water for an unknown name, so the probe gets the same deck."},
    ('ORCA', 'ES.Runtype.GeomOpt.Coordinates'): {
        'Internal': "ORCA's own default (redundant internals); only Cartesian writes COPT."},
    ('CP2K', 'ES.Runtype.GPW.Optimizer'): {
        'BFGS': _FALLBACK,
    },
    ('CP2K', 'ES.Runtype.NEB.PreoptEnds'): {
        'Automatic': _FALLBACK,
        'No': _FALLBACK,
    },
    ('QuantumESPRESSO', 'ES.Runtype.NEB.PreoptEnds'): {
        'Automatic': _FALLBACK,
        'No': _FALLBACK,
    },
    ('CP2K', 'ES.Theory.GPW.Dispersion'): {
        'None': _FALLBACK,
    },
    ('CP2K', 'ES.Theory.GPW.Functional'): {
        'PBE': _FALLBACK,
    },
    ('CP2K', 'ES.Theory.GPW.HubbardOrbital1'): {
        'd': _FALLBACK,
    },
    ('CP2K', 'ES.Theory.GPW.HubbardOrbital2'): {
        'd': _FALLBACK,
    },
    ('CP2K', 'ES.Theory.GPW.HubbardOrbital3'): {
        'd': _FALLBACK,
    },
    ('CP2K', 'ES.Theory.GPW.OTMinimizer'): {
        'DIIS': _FALLBACK,
    },
    ('CP2K', 'ES.Theory.GPW.OTPreconditioner'): {
        'FULL_SINGLE_INVERSE': _FALLBACK,
    },
    ('CP2K', 'ES.Theory.GPW.SpinType'): {
        'Restricted': _FALLBACK,
    },
    ('ECCE-QM', 'ES.Theory.ECCEQM.ExcitedMethod'): {
        'Tamm-Dancoff (TDA, CIS)': _FALLBACK,
    },
    ('ECCE-QM', 'ES.Theory.TDDFT.Spin'): {
        'Singlets': _FALLBACK,
    },
    ('ECCE-QM', 'ES.Theory.ECCEQM.Virtuals'): {
        'Canonical': _FALLBACK,
    },
    ('GAMESS-UK', 'ES.Theory.SCF.Direct'): {
        'Conventional': _FALLBACK,
    },
    ('Gaussian-03', 'ES.Runtype.GeomOpt.InitialHessian'): {
        'Valence Force Field': _FALLBACK,
    },
    ('Gaussian-03', 'ES.Runtype.GeomOpt.SearchFor'): {
        'Minimum': _FALLBACK,
    },
    ('Gaussian-03', 'ES.Runtype.Gradient.Method'): {
        'Analytic': _FALLBACK,
    },
    ('Gaussian-03', 'ES.Runtype.Polar.Method'): {
        'Analytic Polariz. + Hyperpol.': _FALLBACK,
    },
    ('Gaussian-03', 'ES.Runtype.Vibration.Method'): {
        'Analytic': _FALLBACK,
    },
    ('Gaussian-03', 'ES.Theory.SCF.Direct'): {
        'Direct': _FALLBACK,
    },
    ('Gaussian-03', 'ES.Theory.SCF.InitialGuess'): {
        'Gaussian Guess': _FALLBACK,
    },
    ('Gaussian-09', 'ES.Runtype.GeomOpt.InitialHessian'): {
        'Valence Force Field': _FALLBACK,
    },
    ('Gaussian-09', 'ES.Runtype.GeomOpt.SearchFor'): {
        'Minimum': _FALLBACK,
    },
    ('Gaussian-09', 'ES.Runtype.Gradient.Method'): {
        'Analytic': _FALLBACK,
    },
    ('Gaussian-09', 'ES.Runtype.Polar.Method'): {
        'Analytic Polariz. + Hyperpol.': _FALLBACK,
    },
    ('Gaussian-09', 'ES.Runtype.Vibration.Method'): {
        'Analytic': _FALLBACK,
    },
    ('Gaussian-09', 'ES.Theory.DFT.Dispersion'): {
        'None': _FALLBACK,
    },
    ('Gaussian-09', 'ES.Theory.SCF.Direct'): {
        'Direct': _FALLBACK,
    },
    ('Gaussian-09', 'ES.Theory.SCF.InitialGuess'): {
        'Gaussian Guess': _FALLBACK,
    },
    ('Gaussian-16', 'ES.Runtype.GeomOpt.InitialHessian'): {
        'Valence Force Field': _FALLBACK,
    },
    ('Gaussian-16', 'ES.Runtype.GeomOpt.SearchFor'): {
        'Minimum': _FALLBACK,
    },
    ('Gaussian-16', 'ES.Runtype.IRC.Direction'): {
        'Both': _FALLBACK,
    },
    ('Gaussian-16', 'ES.Runtype.Polar.Method'): {
        'Analytic Polariz. + Hyperpol.': _FALLBACK,
    },
    ('Gaussian-16', 'ES.Runtype.Vibration.Method'): {
        'Analytic': _FALLBACK,
    },
    ('Gaussian-16', 'ES.Theory.DFT.Dispersion'): {
        'None': _FALLBACK,
    },
    ('Gaussian-16', 'ES.Theory.ESPCharges'): {
        'None': _FALLBACK,
    },
    ('Gaussian-16', 'ES.Theory.NBOVersion'): {
        'NBO 6': _FALLBACK,
    },
    ('Gaussian-16', 'ES.Theory.SCF.Direct'): {
        'Direct': _FALLBACK,
    },
    ('Gaussian-16', 'ES.Theory.SCF.InitialGuess'): {
        'Gaussian Guess': _FALLBACK,
    },
    ('Gaussian-16', 'ES.Theory.TDDFT.Spin'): {
        'Singlets': _FALLBACK,
    },
    ('Gaussian-98', 'ES.Runtype.GeomOpt.InitialHessian'): {
        'Valence Force Field': _FALLBACK,
    },
    ('Gaussian-98', 'ES.Runtype.GeomOpt.SearchFor'): {
        'Minimum': _FALLBACK,
    },
    ('Gaussian-98', 'ES.Runtype.Gradient.Method'): {
        'Analytic': _FALLBACK,
    },
    ('Gaussian-98', 'ES.Runtype.Polar.Method'): {
        'Analytic Polariz. + Hyperpol.': _FALLBACK,
    },
    ('Gaussian-98', 'ES.Runtype.Vibration.Method'): {
        'Analytic': _FALLBACK,
    },
    ('Gaussian-98', 'ES.Theory.SCF.Direct'): {
        'Direct': _FALLBACK,
    },
    ('Gaussian-98', 'ES.Theory.SCF.InitialGuess'): {
        'Gaussian-98 Guess': _FALLBACK,
    },
    ('MLP', 'ES.Runtype.GeomOpt.Optimizer'): {
        'FIRE': _FALLBACK,
    },
    ('MLP', 'ES.Runtype.MD.Ensemble'): {
        'NVT (Bussi thermostat)': _FALLBACK,
    },
    ('MLP', 'ES.Theory.MLP.Program'): {
        'Python environment': "The input names an engine for ECCE-ML only: calculations from before "
                              "the choice have no value and ran with Python."},
    ('MLP', 'ES.Theory.MLP.Device'): {
        'Automatic': _FALLBACK,
    },
    ('MLP', 'ES.Theory.MLP.Precision'): {
        'float32': _FALLBACK,
    },
    ('MetaDyn', 'ES.Runtype.CPMD.Algorithm'): {
        'Constant Energy': _FALLBACK,
    },
    ('MetaDyn', 'ES.Theory.SCF.LinearAlgorithm'): {
        'CG':
            'Existing ignored control: both generators read Agorithm instead of '
            'Algorithm even with the SCF toggle on.',
        'RMM-DIIS':
            'Existing ignored control: both generators read Agorithm instead of '
            'Algorithm even with the SCF toggle on.',
    },
    ('MetaDyn', 'ES.Theory.SCF.MixingAlgorithm'): {
        'Anderson':
            'Existing ignored control: both generators read Agorithm instead of '
            'Algorithm even with the SCF toggle on.',
        'Broyden':
            'Existing ignored control: both generators read Agorithm instead of '
            'Algorithm even with the SCF toggle on.',
        'Simple':
            'Existing ignored control: both generators read Agorithm instead of '
            'Algorithm even with the SCF toggle on.',
    },
    ('NWChem', 'ES.Runtype.CPMD.Algorithm'): {
        'Constant Energy': _FALLBACK,
    },
    ('NWChem', 'ES.Runtype.ESP.RestraintAlgorithm'): {
        'Hyperbolic': 'Written as "restrain hyperbolic", as is any value but Harmonic.',
    },
    ('NWChem', 'ES.Runtype.GeomOpt.SearchFor'): {
        'Minimum': _FALLBACK,
    },
    ('NWChem', 'ES.Theory.DFT.CorrelationFunctionals'): {
        'VWN 5 (local)': _FALLBACK,
    },
    ('NWChem', 'ES.Theory.DFT.ExchangeFunctionals'): {
        'Mod. Perdew-Wang 1991 (Gradient Corr.)':
            'Existing spelling mismatch: both generators accept Modified, not Mod., '
            'in the active separate-exchange context.',
        'Slater (local)': _FALLBACK,
    },
    ('NWChem', 'ES.Theory.DFT.GridAngular'): {
        'Lebedev': _FALLBACK,
    },
    ('NWChem', 'ES.Theory.DFT.GridDensity'): {
        'Medium': _FALLBACK,
    },
    ('NWChem', 'ES.Theory.DFT.GridPartition'): {
        'Erf1': _FALLBACK,
    },
    ('NWChem', 'ES.Theory.DFT.GridRadial'): {
        'Mura': _FALLBACK,
    },
    ('NWChem', 'ES.Theory.NWPW.CellBoundary'): {
        'periodic': _FALLBACK,
    },
    ('NWChem', 'ES.Theory.NWPW.CellType'): {
        'None': _FALLBACK,
    },
    ('NWChem', 'ES.Theory.SCF.ConvergenceAlgorithm'): {
        'DIIS': _FALLBACK,
        'Quadratic': _FALLBACK,
    },
    ('NWChem', 'ES.Theory.SCF.Solvent'): {
        'Water: 78.4': _FALLBACK,
    },
    ('ORCA', 'ES.Runtype.GeomOpt.ConvergenceGradient'): {
        'Normal': _FALLBACK,
    },
    ('ORCA', 'ES.Runtype.GeomOpt.InitialHessian'): {
        'Default': _FALLBACK,
    },
    ('ORCA', 'ES.Runtype.GeomOpt.SearchFor'): {
        'Minimum': _FALLBACK,
    },
    ('ORCA', 'ES.Runtype.IRC.Direction'): {
        'Both': _FALLBACK,
    },
    ('ORCA', 'ES.Runtype.IRC.InitHess'): {
        'Analytic': _FALLBACK,
    },
    ('ORCA', 'ES.Runtype.NEB.PreoptEnds'): {
        'Automatic': _FALLBACK,
        'No': _FALLBACK,
    },
    ('ORCA', 'ES.Runtype.Vibration.Method'): {
        'Analytic': _FALLBACK,
    },
    ('ORCA', 'ES.Theory.DFT.Grid'): {
        'Default': _FALLBACK,
    },
    ('ORCA', 'ES.Theory.SCF.ConvergenceTolerance'): {
        'Normal': _FALLBACK,
    },
    ('ORCA', 'ES.Theory.SCF.Dispersion'): {
        'None': _FALLBACK,
    },
    ('ORCA', 'ES.Theory.SCF.RIMode'): {
        'None': _FALLBACK,
    },
    ('ORCA', 'ES.Theory.SCF.Relativistic'): {
        'None': _FALLBACK,
    },
    ('ORCA', 'ES.Theory.TDDFT.Spin'): {
        'Singlets': _FALLBACK,
    },
    ('QuantumESPRESSO', 'ES.Runtype.PW.IonThermostat'): {
        'Constant energy (no thermostat)': _FALLBACK,
    },
    ('QuantumESPRESSO', 'ES.Theory.PW.Dispersion'): {
        'None': _FALLBACK,
    },
    ('QuantumESPRESSO', 'ES.Theory.PW.HubbardOrbital1'): {
        '3d': _FALLBACK,
    },
    ('QuantumESPRESSO', 'ES.Theory.PW.HubbardOrbital2'): {
        '3d': _FALLBACK,
    },
    ('QuantumESPRESSO', 'ES.Theory.PW.HubbardOrbital3'): {
        '3d': _FALLBACK,
    },
    ('QuantumESPRESSO', 'ES.Theory.PW.HubbardProjector'): {
        'Orthogonalized atomic (ortho-atomic)': _FALLBACK,
    },
    ('QuantumESPRESSO', 'ES.Theory.PW.HubbardSyntax'): {
        'QE 7.1 or later (HUBBARD card)': _FALLBACK,
    },
    ('QuantumESPRESSO', 'ES.Theory.PW.KPointScheme'): {
        'Automatic (from the cell)': _FALLBACK,
        'Monkhorst-Pack grid': _FALLBACK,
    },
    ('QuantumESPRESSO', 'ES.Theory.PW.Occupations'): {
        'Fixed (insulator)': _FALLBACK,
    },
    ('QuantumESPRESSO', 'ES.Theory.PW.PseudoType'): {
        'Automatic (whatever pseudo_dir provides)': _FALLBACK,
        'Prefer PAW': _FALLBACK,
    },
    ('QuantumESPRESSO', 'ES.Theory.PW.Smearing'): {
        'Gaussian': _FALLBACK,
    },
    ('QuantumESPRESSO', 'ES.Theory.PW.SpinType'): {
        'Restricted': _FALLBACK,
    },
    ('xTB', 'ES.Runtype.GeomOpt.Level'): {
        'normal': _FALLBACK,
        'verytight':
            'Existing dialog/generator mismatch: the accepted alias is vtight; '
            'verytight falls back to normal in both implementations.',
    },
    ('xTB', 'ES.Runtype.MD.Shake'): {
        'off': _FALLBACK,
    },
}

# ---------------------------------------------------------------------------
# Open bugs.  Reported loudly under "KNOWN BUGS", do not fail the run.
# Remove the entry when the bug is fixed; the suite fails if a listed bug
# stops reproducing, so these cannot be left behind either.
#
# Each entry: (code, key_or_dialog, marker) -> explanation
# `marker` is the specific offered/mapped string, or "" for a whole-dialog
# failure.
# ---------------------------------------------------------------------------
XFAIL = {
    # Empty.  The fifteen entries this suite found on its first run were all
    # fixed in the same session:
    #   * NWChem BP86 (GGA) vs BP86 (hybrid)        -> ai.nwchem, alternation
    #   * "None" in the combined-XC list, x4        -> ai.gauss{03,09,16,98}
    #   * except wx.PyDeadObjectError, x4           -> ged{03,09,16,98}theory
    #   * ged03 CheckDependency touching SCRF
    #     widgets built only for DFT                -> ged03theory
    #   * five missing commas in solvent lists      -> ged{03,09,16}theory
    #   * one missing comma in nedtheory
    # Add an entry when a check finds a real bug that is not being fixed in
    # the same change, with enough detail to act on without re-deriving it.
}

# ---------------------------------------------------------------------------
# Deliberate implicit string concatenation inside a list literal, as
# (script, line).  Should stay empty: the legitimate use of implicit
# concatenation is a long message split over lines, which is not in a list.
# ---------------------------------------------------------------------------
KNOWN_CONCATENATION = set()

# ---------------------------------------------------------------------------
# Missing commas currently in the tree.  Each makes both neighbouring entries
# unselectable and inserts a nonsense one in their place.
# ---------------------------------------------------------------------------
CONCATENATION_XFAIL = {}

# ---------------------------------------------------------------------------
# Dialog scripts that are not expected to run headlessly at all.
# ---------------------------------------------------------------------------
SKIP_DIALOGS = {}


# ---------------------------------------------------------------------------
# GUIValues restore round-trips.  See restore.py for the mechanism.
#
# Each case runs the dialog once to get its own freshly constructed state in
# restore-file format, rewrites the named fields, restores that, and asserts
# on the live widget state afterwards.  `expect` keys are GUIValues names;
# each value is a dict of live attributes ('value', 'unit', 'selection',
# 'enabled') that must match exactly.
# ---------------------------------------------------------------------------
RESTORE_CASES = [
    dict(
        name="mopac-no-solvent",
        script="mopactheory.py", category="SE", theory="RPM7",
        changes={"ES.Theory.SCF.SolvationModel": ("None", None),
                 "ES.Theory.SCF.Solvent": ("Custom", None)},
        expect={"ES.Theory.SCF.SolvationModel": {"value": "None"},
                "ES.Theory.SCF.Solvent": {"value": "Custom"}},
        why="The gas-phase model must survive reopening with a saved solvent."),
    dict(
        name="mopac-water-solvent",
        script="mopactheory.py", category="SE", theory="RPM7",
        changes={"ES.Theory.SCF.SolvationModel": ("COSMO", None),
                 "ES.Theory.SCF.Solvent": ("Water", None)},
        expect={"ES.Theory.SCF.SolvationModel": {"value": "COSMO"},
                "ES.Theory.SCF.Solvent": {"value": "Water"}},
        why="Named COSMO solvents use the shared dielectric constants."),
    dict(
        name="mopac-custom-solvent",
        script="mopactheory.py", category="SE", theory="RPM7",
        changes={"ES.Theory.SCF.SolvationModel": ("COSMO", None),
                 "ES.Theory.SCF.Solvent": ("Custom", None),
                 "ES.Theory.SCF.Dielectric": ("30.125", None)},
        expect={"ES.Theory.SCF.Solvent": {"value": "Custom"},
                "ES.Theory.SCF.Dielectric": {"value": "30.125"}},
        why="The custom dielectric must survive reopening a calculation."),
    dict(
        name="orca-legacy-grid-in-functional",
        script="orcatheory.py", category="DFT", theory="RDFT",
        changes={"ES.Theory.DFT.XCFunctionals": ("PBE0 DEFGRID3 D3BJ", None)},
        expect={"ES.Theory.DFT.XCFunctionals": {"value": "PBE0"},
                "ES.Theory.DFT.Grid": {"value": "DefGrid3"},
                "ES.Theory.SCF.Dispersion": {"value": "D3BJ"}},
        why="""
            #644.  A grid keyword left in the functional name must become the
            Grid choice, not a lost or garbled functional.
        """),

    dict(
        name="orca-legacy-dispersion-in-functional",
        script="orcatheory.py", category="DFT", theory="RDFT",
        changes={"ES.Theory.DFT.XCFunctionals": ("PBE0 D3BJ", None)},
        expect={"ES.Theory.DFT.XCFunctionals": {"value": "PBE0"},
                "ES.Theory.SCF.Dispersion": {"value": "D3BJ"}},
        why="""
            #593.  A calculation whose functional name carried the dispersion
            ("PBE0 D3BJ") restored as the default functional with no
            dispersion; re-saving then lost both.
        """),

    dict(
        name="orca-custom-solvent",
        script="orcatheory.py", category="DFT", theory="RDFT",
        changes={"ES.Theory.SCF.UseSolvation": ("1", None),
                 "ES.Theory.SCF.Solvent": ("Custom", None),
                 "ES.Theory.SCF.Dielectric": ("31.5", None),
                 "ES.Theory.SCF.RefractiveIndex": ("1.38", None)},
        expect={"ES.Theory.SCF.Solvent": {"value": "Custom"},
                "ES.Theory.SCF.Dielectric": {"value": "31.5"},
                "ES.Theory.SCF.RefractiveIndex": {"value": "1.38"}},
        why="""
            #642.  The Custom solvent and its two numbers must come back from
            a saved calculation, or re-saving silently runs another solvent.
        """),

    dict(
        name="g16-custom-solvent",
        script="ged16theory.py", category="SCF", theory="RHF",
        changes={"ES.Theory.SCF.UseSCRF": ("1", None),
                 "ES.Theory.SCF.Solvent": ("Custom", None),
                 "ES.Theory.SCF.Dielectric": ("31.5", None),
                 "ES.Theory.SCF.RefractiveIndex": ("1.38", None)},
        expect={"ES.Theory.SCF.Solvent": {"value": "Custom"},
                "ES.Theory.SCF.Dielectric": {"value": "31.5"},
                "ES.Theory.SCF.RefractiveIndex": {"value": "1.38"}},
        why="""
            #642.  Same for Gaussian 16.
        """),

    dict(
        name="g16-manual-solvent-is-custom",
        script="ged16theory.py", category="SCF", theory="RHF",
        changes={"ES.Theory.SCF.UseSCRF": ("1", None),
                 "ES.Theory.SCF.Solvent": ("Manual", None),
                 "ES.Theory.SCF.Dielectric": ("31.5", None)},
        expect={"ES.Theory.SCF.Solvent": {"value": "Custom"},
                "ES.Theory.SCF.Dielectric": {"value": "31.5"}},
        why="""
            #642.  The old "Manual" solvent is "Custom" now; a calculation
            saved with it must reopen as Custom, not the default solvent.
        """),

    dict(
        name="orca-memory-stale-unit",
        script="orcatheory.py", category="DFT", theory="RDFT",
        changes={"ES.Theory.SCF.MemorySize": ("1000", "Megabytes / core")},
        expect={"ES.Theory.SCF.MemorySize":
                {"value": 1, "unit": "Gigabytes / core"}},
        why="""
            Issue #77, the live 1000x case.  A calc saved when ORCA's Memory
            Per Core meant MB (default 1000, commit 6619e05) restored into the
            field that means GB since 78bb8d0 produced "%maxcore 1000000" --
            1 TB per core -- from a dialog reading "1000 Gigabytes / core",
            with nothing typed in.  The stored unit differs from the widget's,
            so the widget must keep its own default (1) and its own unit
            label.  If this case ever restores 1000, the 1000x bug is back.
        """),

    dict(
        name="orca-memory-matching-unit",
        script="orcatheory.py", category="DFT", theory="RDFT",
        changes={"ES.Theory.SCF.MemorySize": ("12", None)},
        expect={"ES.Theory.SCF.MemorySize":
                {"value": 12, "unit": "Gigabytes / core"}},
        why="""
            The other direction, and the reason #77's fix cannot simply
            ignore stored values: when the stored unit DOES match the widget's,
            the value must still be restored.  Without this case, "keep the
            default whenever anything looks odd" would pass the case above
            while quietly breaking every normal restore.
        """),

    dict(
        name="g16-memory-stale-megawords",
        script="ged16theory.py", category="SCF", theory="RHF",
        changes={"ES.Theory.SCF.MemorySize": ("1600", "Megawords")},
        expect={"ES.Theory.SCF.MemorySize":
                {"value": 6, "unit": "Gigabytes"}},
        resent=["ES.Theory.SCF.MemorySize"],
        why="""
            The original #77 report: a Gaussian Memory field showing
            "Megawords" despite a verified-correct source, because
            FinalizeSetting() called SetUnit(unit) with whatever was persisted
            in the calc's stored data.  The unit label must come from
            ged16theory.py's own constructor, never from the restore file.
            The default it shows instead must be sent again AFTER
            #INITIALIZED, or calced never marks the calc modified and Launch
            reuses a deck made from the old number (Calculation-9-2: the
            dialog read 6 GB, the deck said %Mem=1800GB).
        """),

    dict(
        name="g16-memory-converted-megawords",
        script="ged16theory.py", category="SCF", theory="RHF",
        changes={"ES.Theory.SCF.MemorySize": ("14", "Gigabytes")},
        expect={"ES.Theory.SCF.MemorySize":
                {"value": 14, "unit": "Gigabytes"}},
        resent=[],
        why="""
            What calced hands the dialog for a stored 1800 Megawords once
            GUIValues::load() has converted it (tests/guivalues checks that
            half).  It must be restored, not replaced by the default, and
            nothing may be re-sent: an unchanged restore is not an edit.
        """),

    dict(
        name="nwchem-memory-converted-per-core",
        script="nedtheory.py", category="DFT", theory="RDFT",
        changes={"ES.Theory.SCF.MemorySize": ("5", "Gigabytes")},
        expect={"ES.Theory.SCF.MemorySize":
                {"value": 5, "unit": "Gigabytes / core"}},
        resent=[],
        why="""
            NWChem's field was plain "Megawords" and is now "Gigabytes /
            core"; calced's conversion yields "Gigabytes".  The per-core
            qualifier says what the number is per, not its unit, so the
            converted value must be restored rather than dropped.
        """),

    dict(
        name="nwchem-cosmo-solvent-old-debye-string",
        script="nedtheory.py", category="DFT", theory="RDFT",
        changes={"ES.Theory.SCF.Solvent": ("Methanol: 33.0 Debye", None)},
        expect={"ES.Theory.SCF.Solvent": {"value": "Methanol: 33.0",
                                          "selection": 1}},
        forbid=("Debye",),
        why="""
            The dielectric constant is a relative permittivity and has no
            unit; calcs saved with "Methanol: 33.0 Debye" must still show
            methanol (not the Water default) and no COSMO string may carry
            the unit any more (#848).
        """),

    dict(
        name="g16-menu-and-toggle-restore",
        script="ged16theory.py", category="SCF", theory="RHF",
        changes={"ES.Theory.SCF.Direct": ("To Disk", None),
                 "ES.Theory.SCF.InitialGuess": ("Huckel", None)},
        expect={"ES.Theory.SCF.Direct": {"value": "To Disk",
                                         "selection": 2}},
        why="""
            A plain, unit-free restore of a combo box, so the unit-drift logic
            added for #77 is shown not to have disturbed the ordinary path
            that the majority of fields take.
        """),
]


# ---------------------------------------------------------------------------
# Codes that are fully wired (dialog + generator + template) but deliberately
# not offered in the New Calculation menu.  Checked in both directions: a code
# listed here that IS reachable, or reachable-again, is a failure, so a
# disconnection cannot be quietly undone and this list cannot rot.
#
# The removed menu-registration XML is kept verbatim in
# data/client/config/disabled-codes-archive.txt, so any of these can be put
# back by copy-paste.
# ---------------------------------------------------------------------------
# ---------------------------------------------------------------------------
# Codes ECCE no longer supports, and no longer maintains.
#
# Distinct from NOT_IN_MENU, which only records that a code is absent from the
# New Calculation menu. Generator probes still cover these codes because
# stored calculations can regenerate decks. Unrelated blank dialog defaults
# are reported for review instead of failing maintained-code checks.
# ---------------------------------------------------------------------------
RETIRED = {
    "Gaussian-03": "No longer supported (2026-09-22).",
    "Gaussian-98": "No longer supported (2026-09-22).",
    "GAMESS-UK": "No longer supported (2026-09-22).",
    "Gaussian-09": "No longer supported (2026-10-20).",
    #  DirDyVTST, Polyrate and Amica are gone altogether (#873): no .edml,
    #  so nothing for this suite to see.
    #  NOT listed: MetaDyn, whose .edml declares codeName="NWChem" -- it is
    #  NWChem's plane-wave metadynamics front end rather than a code of its
    #  own, and NWChem is maintained.  It is also the only plane-wave-only
    #  .edml, which is what QuantumESPRESSO.edml was modelled on.
}


NOT_IN_MENU = {
    "Gaussian-03": "Disconnected 2026-08-30 (issue #11).",
    "Gaussian-98": "Disconnected 2026-08-30 (issue #11).",
    "Gaussian-09": "Disconnected 2026-10-20 (retired); existing calculations "
                   "still open.",
    "MetaDyn": "Disconnected 2026-08-30 (issue #11); the Metadynamics editor "
               "tool registration was archived with it.",
    "GAMESS-UK": "Disconnected 2026-09-21.  Fully wired -- guktheory.py, "
                 "gukruntype.py, ai.gamess-uk, gamess-uk.tpl -- and its "
                 "files are untouched, so existing GAMESS-UK calculations "
                 "still open; only creating a new one from the menu is gone.",
}


# ---------------------------------------------------------------------------
# <TheorySummary> keys that legitimately have no dialog widget.
#   code -> {key: why}
# ---------------------------------------------------------------------------
KNOWN_UNBUILT_SUMMARY_KEYS = {}
