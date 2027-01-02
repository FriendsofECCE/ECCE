from templates import *

# Composite methods: own basis and dispersion; keep with orcatheory.dlg and ai.orca.
COMPOSITES_3C = ("B97-3c", "HF-3c", "PBEh-3c", "r2SCAN-3c", "wB97X-3c")
# Functionals with their own dispersion (D3 or VV10): no second correction.
OWN_DISPERSION = ("B97-D3", "wB97X-D3", "wB97X-V", "wB97M-V", "B97M-V")

# ECCE ORCA "Theory Details" dialog (issue #38, reduced scope).
#
# Deliberately minimal: every field here corresponds to an AbiDict key
# ai.orca (scripts/parsers/ai.orca) actually reads. Modeled on
# ged16theory.py, but that file exposes many SCF/DFT options ai.orca
# has no equivalent handling for yet (algorithm choice, level shift,
# grid density, ...) -- adding those widgets here without ai.orca
# consuming them would just be dead UI, so they're left out until the
# input generator grows to match. The XCFunctionals choice list below
# is kept in lockstep with ai.orca's DFTXCFun translation table -- every
# entry here must have a matching entry there.
#
# 2026-09-21 session (Priority 2, issue #38 follow-up): added SCF
# convergence tolerance, RIJCOSX (+ auxiliary basis), and widened the
# DFT functional list -- every new "! <keyword>" route-card token added
# here was round-tripped against a real ORCA 6.1.1 install first (small
# water-molecule single points/opts; see scratch test notes in the PR/
# issue discussion). Geometry/Frequency runtype-specific options went
# into orcaruntype.py instead, matching Gaussian-16's split.

class OrcaTheoryFrame(EcceFrame):
    def __init__(self, parent, title, app, helpURL=""):
        EcceFrame.__init__(self, parent, title)
        panel = OrcaTheoryPanel(self, helpURL)
        self.Finalize()

class OrcaTheoryPanel(EccePanel):
    def __init__(self, parent, helpURL=""):
        EccePanel.__init__(self, parent, helpURL)

        # The GFN methods are xtb's: no SCF, RI or solvation setting reaches it.
        if EcceGlobals.Category == "SE":
            self.AddMemory()
            self.AddButtons()
            return

        # SCF CONVERGENCE -- ConvergenceTolerance maps to one of ORCA's
        # own simple-input convergence keywords (e.g. "! TightSCF") on
        # the route line; "Normal" emits nothing (ORCA's own default).
        # Verified against real ORCA 6.1.1: LooseSCF/TightSCF/
        # VeryTightSCF all accepted and visibly changed the printed
        # "Convergence Tolerance" TolE/TolErr values.
        scfSizer = EcceBoxSizer(self, label="SCF Convergence", cols=2)
        self.maxIterationsSpin = EcceSpinCtrl(self,
                                              hardRange="[0..)",
                                              name="ES.Theory.SCF.ConvergenceIterations",
                                              default=64,
                                              label="Max. Iterations:")
        scfSizer.AddWidget(self.maxIterationsSpin)

        scfConvChoice = ["Normal",
                         "Loose",
                         "Tight",
                         "Very Tight"]
        self.scfConv = EcceComboBox(self,
                                    choices=scfConvChoice,
                                    name="ES.Theory.SCF.ConvergenceTolerance",
                                    default=0,
                                    label="Convergence:",
                                    export=1)
        scfSizer.AddWidget(self.scfConv)

        #  "! UseSym".  Without it ORCA's ORBITAL ENERGIES block carries
        #  no Irrep column, so the MO table has no symmetry column to
        #  fill -- ai.orca's SymmetryToken reads this, and orca.orbsym
        #  parses the result.  Off by default because UseSym changes what
        #  ORCA computes: it constrains the SCF to the detected point
        #  group, which is not always what the user wants.
        #  "Use symmetry" now lives on the Calculation Editor's own page,
        #  beside the point group the symmetry search found, so the key
        #  has one owner.  ai.orca reads the shared ES.Theory.UseSymmetry
        #  and still honours the old ORCA-only key for calculations that
        #  stored one.
        self.panelSizer.Add(scfSizer)

        # ai.orca writes %scf GuessMix: a UHF/UKS singlet otherwise keeps
        # the closed-shell solution where a broken-symmetry one is lower.
        if EcceGlobals.Theory in ("UHF", "UDFT"):
            guessSizer = EcceBoxSizer(self, label="Initial Guess", cols=1)
            self.bsGuess = EcceCheckBox(self,
                                        label=" Broken-symmetry guess (mix HOMO and LUMO)",
                                        name="ES.Theory.SCF.BrokenSymmetryGuess",
                                        default=False,
                                        export=1)
            guessSizer.AddWidget(self.bsGuess)
            if int(os.environ.get("ECCE_FRAGMENTS") or 0) >= 2:
                self.fragGuess = EcceCheckBox(self,
                                              label=" Starting guess from fragments (their charges and spins)",
                                              name="ES.Theory.SCF.FragmentGuess",
                                              default=False,
                                              export=1)
                guessSizer.AddWidget(self.fragGuess)
            self.panelSizer.Add(guessSizer)

        # Both RI modes share the Coulomb-fitting auxiliary basis.
        riSizer = EcceBoxSizer(self, label="RI Approximation", cols=2)
        self.riMode = EcceComboBox(self,
                                   label="RI approximation:",
                                   name="ES.Theory.SCF.RIMode",
                                   choices=["None", "RIJCOSX", "RIJONX"],
                                   default=0,
                                   export=1)
        riSizer.AddWidget(self.riMode)

        auxBasisChoice = ["def2/J",
                          "def2/JK",
                          "SARC/J",
                          "x2c/J"]
        self.auxBasis = EcceComboBox(self,
                                     choices=auxBasisChoice,
                                     name="ES.Theory.SCF.RIJCOSXAuxBasis",
                                     default=0,
                                     label="Auxiliary Basis:",
                                     export=1)
        riSizer.AddWidget(self.auxBasis)
        self.panelSizer.Add(riSizer)

        # MEMORY -- ORCA's "%maxcore" is memory PER CORE, in MB (confirmed
        # against a real ORCA 6.1.1 run: reported "Max core memory ... N MB"
        # matches the per-process setting, not a job total) -- same
        # convention as NWChem's "Gigabytes / core" MemorySize widget in
        # nedtheory.py. Entered value is per-core GB; ai.orca's
        # ORCABlocks converts it to the MB/core ORCA's own %maxcore
        # directive actually needs.
        self.AddMemory()


        # DFT FUNCTIONAL -- keep in sync with ai.orca's DFTXCFun map
        if EcceGlobals.Category == "DFT":
            dftSizer = EcceBoxSizer(self, label="DFT Functional", cols=1)

            # Every entry verified as a real ORCA 6.1.1 route-card
            # keyword (small water-molecule RKS single points, no
            # "ERROR"/"not recognized" and a normal SCF run for each) --
            # keep in lockstep with ai.orca's DFTXCFun map.
            #  ALPHABETICAL. The list is long enough now that scanning
            #  it matters more than any grouping, and a user looking for
            #  a named functional should not have to know whether it is
            #  a hybrid, a range-separated hybrid or a double hybrid.
            #
            #  THE DEFAULT IS SELECTED BY NAME BELOW, not by a literal
            #  index. That is the whole reason this reordering is safe:
            #  EcceComboBox takes an integer, and every previous addition
            #  to a functional list in this tree had to be appended
            #  rather than inserted precisely because a bare index
            #  silently follows whatever ends up in that slot.
            #
            #  Verified against the real ORCA 6.1.1 binary: every entry
            #  here runs on water/def2-SVP. SCAN, M11 and MN15 are
            #  absent because 6.1.1 does not have them under those names,
            #  The "-3c" composites carry their own basis set and
            #  dispersion; ai.orca then writes only the composite keyword.
            xcFuncChoice = [
                            "B2GP-PLYP",
                            "B2PLYP",
                            "B3LYP",
                            "B97-3c",
                            "B97-D3",
                            "B97M-V",
                            "BLYP",
                            "BP86",
                            "CAM-B3LYP",
                            "DSD-BLYP",
                            "DSD-PBEP86",
                            "HF-3c",
                            "LC-BLYP",
                            "M06",
                            "M062X",
                            "M06L",
                            "mPW2PLYP",
                            "PBE",
                            "PBE0",
                            "PBEh-3c",
                            "PWPB95",
                            "r2SCAN",
                            "r2SCAN-3c",
                            "revPBE",
                            "revTPSS",
                            "RPBE",
                            "TPSS",
                            "TPSSh",
                            "wB2PLYP",
                            "wB97M-V",
                            "wB97X",
                            "wB97X-3c",
                            "wB97X-D3",
                            "wB97X-V"]
            #  By NAME, so the sorted order above cannot change which
            #  functional is selected by default.
            xcFuncDefault = xcFuncChoice.index("B3LYP")

            self.xcFunc = EcceComboBox(self,
                                       choices=xcFuncChoice,
                                       name="ES.Theory.DFT.XCFunctionals",
                                       default=xcFuncDefault,
                                       label="Functional:",
                                       export=1)
            dftSizer.AddWidget(self.xcFunc)
            self.compNote = wx.StaticText(self,
                label="the composite carries its own basis")
            dftSizer.AddWidget(self.compNote)
            self.panelSizer.Add(dftSizer)

        # DISPERSION -- its own setting, for HF as well as DFT (ORCA 6.1.1
        # accepts "HF D3BJ"/"HF D4" and prints a dispersion correction).
        # ai.orca maps "D3(0)" to ORCA's D3ZERO keyword.
        if EcceGlobals.Category in ("SCF", "DFT"):
            dispSizer = EcceBoxSizer(self, label="Dispersion", cols=1)
            self.dispersion = EcceComboBox(self,
                                           choices=["None", "D3BJ", "D3(0)", "D4"],
                                           name="ES.Theory.SCF.Dispersion",
                                           default=0,
                                           label="Correction:",
                                           export=1)
            dispSizer.AddWidget(self.dispersion)
            self.panelSizer.Add(dispSizer)

        # INTEGRATION GRID -- DFT only; ai.orca writes DEFGRID1/2/3 as its
        # own keyword, "Default" writes none.
        if EcceGlobals.Category == "DFT":
            gridSizer = EcceBoxSizer(self, label="Integration Grid", cols=1)
            self.dftGrid = EcceComboBox(self,
                                        choices=["Default", "DefGrid1",
                                                 "DefGrid2", "DefGrid3"],
                                        name="ES.Theory.DFT.Grid",
                                        default=0,
                                        label="Grid:",
                                        export=1)
            gridSizer.AddWidget(self.dftGrid)
            self.panelSizer.Add(gridSizer)

        # SOLVATION -- ORCA had none at all: zero references to CPCM, SMD
        # or solvation in either this dialog or ai.orca, so every ORCA job
        # ECCE generated was gas phase with no way to say otherwise.
        # Offered for every category, because ORCA's CPCM works with HF,
        # DFT and the correlated methods alike -- the same reasoning as
        # issue #98 for Gaussian, where solvation was present for DFT and
        # MP but missing for plain HF.
        solvSizer = EcceBoxSizer(self, label="Solvation", cols=2)

        self.useSolvation = EcceCheckBox(self,
                                         label=" Use implicit solvation",
                                         name="ES.Theory.SCF.UseSolvation",
                                         default=False,
                                         export=1)
        solvSizer.AddWidget(self.useSolvation)

        # CPCM is ORCA's conductor-like polarizable continuum model.
        # SMD is Truhlar's model, requested through CPCM's own block
        # (%cpcm smd true / SMDsolvent), not as a separate route keyword.
        self.solvModel = EcceComboBox(self,
                                      choices=["CPCM", "SMD"],
                                      name="ES.Theory.SCF.SolvationModel",
                                      default=0,
                                      label="Model:",
                                      export=1)
        solvSizer.AddWidget(self.solvModel)

        # EVERY NAME HERE WAS VERIFIED AGAINST THE REAL ORCA 6.1.1
        # BINARY, not taken from documentation: each was submitted as
        # "! HF STO-3G CPCM(<name>)" and checked for ORCA's "INPUT ERROR"
        # response, which is how it rejects an unknown solvent. All 21
        # were accepted. Keep in lockstep with ai.orca's SolvationToken --
        # a name this dialog offers that the generator does not know
        # produces an empty keyword and a silently gas-phase job, which
        # is the single most repeated bug shape in this codebase.
        self.solvent = EcceComboBox(self,
                                    choices=["water",
                                             "acetonitrile",
                                             "acetone",
                                             "ammonia",
                                             "benzene",
                                             "CCl4",
                                             "CH2Cl2",
                                             "chloroform",
                                             "cyclohexane",
                                             "DMF",
                                             "DMSO",
                                             "ethanol",
                                             "heptane",
                                             "hexane",
                                             "methanol",
                                             "nitromethane",
                                             "octanol",
                                             "pyridine",
                                             "THF",
                                             "toluene",
                                             "Custom"],
                                    name="ES.Theory.SCF.Solvent",
                                    default=0,
                                    label="Solvent:",
                                    export=1)
        solvSizer.AddWidget(self.solvent)

        # Custom (a mixture with no name in ORCA's list) is written as
        # %cpcm epsilon/refrac, which SMD has no equivalent for.
        self.dielectric = EcceFloatInput(self,
                                         default=30.0,
                                         name="ES.Theory.SCF.Dielectric",
                                         label="Dielectric constant:",
                                         hardRange="(0..)",
                                         export=1)
        solvSizer.AddWidget(self.dielectric)
        self.refrac = EcceFloatInput(self,
                                     default=1.4,
                                     name="ES.Theory.SCF.RefractiveIndex",
                                     label="Refractive index:",
                                     hardRange="(0..)",
                                     export=1)
        solvSizer.AddWidget(self.refrac)
        self.panelSizer.Add(solvSizer)

        # EXCITED STATES -- ai.orca writes a %tddft block.  No triplets-only
        # choice: ORCA's `triplets true` adds them to the singlets.  Only SCF and DFT
        # categories: ORCA's TD-DFT/CIS needs an SCF reference.
        if EcceGlobals.Category in ("SCF", "DFT"):
            tdSizer = EcceBoxSizer(self, label="Excited States (TD-DFT)", cols=2)
            self.useTDDFT = EcceCheckBox(self,
                                         label=" Calculate excited states",
                                         name="ES.Theory.TDDFT.Use",
                                         default=False,
                                         export=1)
            tdSizer.AddWidget(self.useTDDFT)
            self.tdRoots = EcceSpinCtrl(self,
                                        hardRange="[1..)",
                                        name="ES.Theory.TDDFT.NStates",
                                        default=10,
                                        label="Number of states:",
                                        export=1)
            tdSizer.AddWidget(self.tdRoots)
            self.tdSpin = EcceComboBox(self,
                                       choices=["Singlets",
                                                "Singlets and triplets"],
                                       name="ES.Theory.TDDFT.Spin",
                                       default=0,
                                       label="Spin:",
                                       export=1)
            tdSizer.AddWidget(self.tdSpin)
            self.tdTDA = EcceCheckBox(self,
                                      label=" Tamm-Dancoff approximation",
                                      name="ES.Theory.TDDFT.TDA",
                                      default=False,
                                      export=1)
            tdSizer.AddWidget(self.tdTDA)
            self.panelSizer.Add(tdSizer)

        relSizer = EcceBoxSizer(self, label="Relativistic Hamiltonian", cols=1)
        self.relativistic = EcceComboBox(self,
                                         choices=["None", "ZORA", "DKH2", "X2C"],
                                         name="ES.Theory.SCF.Relativistic",
                                         default=0,
                                         label="Hamiltonian:",
                                         export=1)
        relSizer.AddWidget(self.relativistic)
        self.panelSizer.Add(relSizer)

        # EPR properties: ai.orca writes a %eprnmr block.
        if EcceGlobals.Category in ("SCF", "DFT"):
            eprSizer = EcceBoxSizer(self, label="EPR Properties", cols=1)
            self.useEPR = EcceCheckBox(self, label=" Calculate EPR properties",
                                       name="ES.Theory.EPR.Use",
                                       default=False, export=1)
            eprSizer.AddWidget(self.useEPR)
            self.eprG = EcceCheckBox(self, label=" g tensor",
                                     name="ES.Theory.EPR.GTensor",
                                     default=True, export=1)
            eprSizer.AddWidget(self.eprG)
            self.eprHF = EcceCheckBox(self,
                                      label=" Hyperfine couplings (A_iso, A_dip, A_orb)",
                                      name="ES.Theory.EPR.Hyperfine",
                                      default=True, export=1)
            eprSizer.AddWidget(self.eprHF)
            self.eprElements = EcceTextInput(self, name="ES.Theory.EPR.Elements",
                                             default="",
                                             label="Elements for hyperfine (empty: all):",
                                             export=1)
            eprSizer.AddWidget(self.eprElements)
            self.panelSizer.Add(eprSizer)

        self.AddButtons()

    def AddMemory(self):
        memSizer = EcceBoxSizer(self, label="Memory", cols=1)
        # Upper bound of 512 GB/core: nothing real needs more, and it
        # stops a legacy MB-era stored value (this field meant MB until
        # 78bb8d0, with default=1000) from being accepted as gigabytes.
        # ai.orca has a matching guard for values that slip past this.
        self.memSize = EcceSpinCtrl(self,
                                    hardRange="[0..512]",
                                    unit="Gigabytes / core",
                                    name="ES.Theory.SCF.MemorySize",
                                    default=1,
                                    label="Memory Per Core:",
                                    export=1)
        memSizer.AddWidget(self.memSize)
        self.panelSizer.Add(memSizer)

    def CheckDependency(self):
        if EcceGlobals.Category == "SE":
            return
        comp = (EcceGlobals.Category == "DFT" and
                self.xcFunc.GetValue() in COMPOSITES_3C)
        if EcceGlobals.Category == "DFT":
            self.compNote.Show(comp)
        if EcceGlobals.Category in ("SCF", "DFT"):
            self.dispersion.Enable(not comp and not (EcceGlobals.Category == "DFT" and
                                                     self.xcFunc.GetValue() in OWN_DISPERSION))
        self.auxBasis.Enable(self.riMode.GetValue() != "None")
        # Grey the solvation controls out until solvation is asked for,
        # matching how auxBasis follows the RI mode above.
        useSolv = self.useSolvation.GetValue()
        self.solvModel.Enable(useSolv)
        self.solvent.Enable(useSolv)
        custom = (useSolv and self.solvModel.GetValue() == "CPCM" and
                  self.solvent.GetValue() == "Custom")
        self.dielectric.Enable(custom)
        self.refrac.Enable(custom)
        if EcceGlobals.Category in ("SCF", "DFT"):
            useTD = self.useTDDFT.GetValue()
            self.tdRoots.Enable(useTD)
            self.tdSpin.Enable(useTD)
            self.tdTDA.Enable(useTD)
            useEPR = self.useEPR.GetValue()
            self.eprG.Enable(useEPR)
            self.eprHF.Enable(useEPR)
            self.eprElements.Enable(useEPR and self.eprHF.GetValue())


frame = OrcaTheoryFrame(None,
                        title="ECCE ORCA Editor: Theory Details",
                        app=app,
                        helpURL="")
