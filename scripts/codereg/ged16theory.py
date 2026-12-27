from templates import *

class Ged16TheoryFrame(EcceFrame):
    def __init__(self, parent, title, app, helpURL=""):
        EcceFrame.__init__(self, parent, title)
        panel = Ged16TheoryPanel(self, helpURL)
        self.Finalize()
        
class Ged16TheoryPanel(EccePanel):
    def __init__(self,parent,helpURL=""):
        EccePanel.__init__(self, parent, helpURL)

        # SCF SETTINGS
        generalSizer = EcceBoxSizer(self, style = 1, cols = 2)
        
        scfComputedChoice = ["Direct",
                             "In Core",
                             "To Disk"]
        self.scfComputed = EcceComboBox(self,
                                        choices = scfComputedChoice,
                                        name = "ES.Theory.SCF.Direct",
                                        default = 0,
                                        label = "SCF Computed:")
        generalSizer.AddWidget(self.scfComputed)

        if EcceGlobals.Category != "SE":
            initGuessChoice = ["Gaussian Guess",
                               "Core Hamiltonian",
                               "Extended Huckel"]
        else:
            initGuessChoice = ["Gaussian Guess",
                               "Extended Huckel"]
        self.initGuess = EcceComboBox(self,
                                      choices = initGuessChoice,
                                      name = "ES.Theory.SCF.InitialGuess",
                                      default = 0,
                                      label = "Orbital Initial Guess:")
        generalSizer.AddWidget(self.initGuess)
        self.panelSizer.Add(generalSizer)

        if (EcceGlobals.Theory in ("UHF", "UDFT") and
                int(os.environ.get("ECCE_FRAGMENTS") or 0) >= 2):
            guessSizer = EcceBoxSizer(self, label="Initial Guess", cols=1)
            self.fragGuess = EcceCheckBox(self,
                                          label=" Starting guess from fragments (their charges and spins)",
                                          name="ES.Theory.SCF.FragmentGuess",
                                          default=False,
                                          export=1)
            guessSizer.AddWidget(self.fragGuess)
            self.panelSizer.Add(guessSizer)

        # GENERAL OPTIONS
        genopsSizer = EcceBoxSizer(self, "General Options", 2)
        self.checkPointBox = EcceCheckBox(self,
                                          label = " Create Checkpoint File",
                                          name = "ES.Theory.CreateCheckpoint",
                                          default = True,
                                          export = 1)
        genopsSizer.AddWidget(self.checkPointBox)

        #  "Use Available Symmetry" now lives on the Calculation Editor's
        #  own page, beside the point group the symmetry search found, so
        #  the two are read together: whether there is any symmetry to
        #  exploit and whether the job is being asked to exploit it.
        #  Leaving a copy here as well would give the key two owners, and
        #  whichever was touched last would win.
        
        self.useCartesianBox = EcceCheckBox(self,
                                           label = " Use Cartesian Coordinates",
                                           name = "ES.Theory.UseCartesian",
                                           default = False,
                                           export = 1)
        genopsSizer.AddWidget(self.useCartesianBox)

# Added by Andy 10/10/2016        
        self.useNBOBox = EcceCheckBox(self,
                                           label = " Do NBO calculation",
                                           name = "ES.Theory.UseNBO",
                                           default = False,
                                           export = 1)
        genopsSizer.AddWidget(self.useNBOBox)
        #  G16 C.01 and later call NBO 7 through gaunbo7 (Pop=NBO7);
        #  earlier revisions and an NBO 6 installation use Pop=NBO6.
        #  The built-in choice (Pop=NBO) needs no external program, so it is
        #  the default: most machines have no NBO 6 or 7 (#1567).
        self.nboVersion = EcceComboBox(self,
                                       choices = ["NBO 7", "NBO 6", "Built-in (NBO 3.1)"],
                                       name = "ES.Theory.NBOVersion",
                                       default = 2,
                                       label = "NBO version:",
                                       export = 1)
        genopsSizer.AddWidget(self.nboVersion)

        self.useHirshfeldBox = EcceCheckBox(self,
                                           label = " Hirshfeld and CM5 charges",
                                           name = "ES.Theory.UseHirshfeld",
                                           default = False,
                                           export = 1)
        genopsSizer.AddWidget(self.useHirshfeldBox)

        #  Gaussian does one ESP fit per job (naming both CHelpG and MK
        #  fits once only), so the two are a choice, not two tick boxes.
        self.espCharges = EcceComboBox(self,
                                       choices = ["None", "Merz-Kollman", "CHelpG"],
                                       name = "ES.Theory.ESPCharges",
                                       default = 0,
                                       label = "ESP-fitted charges:")
        genopsSizer.AddWidget(self.espCharges)

        self.useMayerBox = EcceCheckBox(self,
                                           label = " Do Mayer BO",
                                           name = "ES.Theory.UseMayer",
                                           default = False,
                                           export = 1)
        genopsSizer.AddWidget(self.useMayerBox)
   # Use AIM
        self.useAIMBox = EcceCheckBox(self,
                                           label = " Do AIM CP",
                                           name = "ES.Theory.UseAIM",
                                           default = False,
                                           export = 1)
        genopsSizer.AddWidget(self.useAIMBox)
            
#        self.useAIM = EcceCheckBox(self, #useAIM
#                                         label = " Use AIM",
#                                         name = "ES.Theory.UseAIM",
#                                         default = False)
#        genopsSizer.AddWidget(self.useAIM)
#            # AIM type
#        aimChoice = ["Charges",
#                      "AtomicProperties",
#                      "AtomicSurfaces",
#                      "BondOrders",
#                      "CriticalPoints",
#                      "All",
#                      "Tight"]
#        self.aim = EcceComboBox(self,
#                                        choices = aimChoice,
#                                        name = "ES.Theory.AIM.AIM",
#                                        label = "AIM type:",
#                                        default = 0)
#        genopsSizer.AddWidget(self.aim)

#end added by Andy 10/10/2016
#       self.panelSizer.Add(genopsSizer)

        
        self.panelSizer.Add(genopsSizer)

        # MEMEORY/DISK LIMIT
        if EcceGlobals.Category == "SCF":
            memTitle = "Memory/Disk Limits"
        else:
            memTitle = "Memory Limit"
        memorySizer = EcceBoxSizer(self,
                                   label = memTitle,
                                   cols = 4)
        
        self.memoryBox = EcceCheckBox(self,
                                      label = " Memory:",
                                      name = "ES.Theory.SCF.Memory",
                                      default = True)
        memorySizer.AddWidget(self.memoryBox)
        
        self.memorySpin = EcceSpinCtrl(self,
                                       hardRange = "[0..)",
                                       unit = "Gigabytes",
                                       name = "ES.Theory.SCF.MemorySize",
                                       default = 6,
                                       export = 1)
        memorySizer.AddWidget(self.memorySpin)

        if EcceGlobals.Category == "SCF":
            self.diskBox = EcceCheckBox(self,
                                        label = " Disk:",
                                        name = "ES.Theory.SCF.Disk",
                                        default = False)
            memorySizer.AddWidget(self.diskBox)
        
            self.diskSpin = EcceSpinCtrl(self,
                                         hardRange = "[0..)",
                                         unit = "Megawords",
                                         name = "ES.Theory.SCF.DiskSize",
                                         default = 64,
                                         export = 1)
            memorySizer.AddWidget(self.diskSpin)
        self.panelSizer.Add(memorySizer)

        # SCF CONVERGENCE
        scfSizer = EcceBoxSizer(self,
                                label = "SCF Convergence",
                                cols = 2)
        
        if (EcceGlobals.RunType != "Energy" or
            EcceGlobals.Category == "MP" or
            EcceGlobals.Category == "CC" or
            EcceGlobals.Category == "CI"):
            densityDefault = 1.0e-08
        else:
            densityDefault = 0.0001
        self.densityInput = EcceExpInput(self,
                                         default = densityDefault,
                                         name = "ES.Theory.SCF.ConvergenceDensity.Value",
                                         softRange = "[1e-10..1e-2]",
                                         hardRange = "(0..)",
                                         label = "Delta Density:")
        scfSizer.AddWidget(self.densityInput)

        algorithmDefault = 0
        if ((EcceGlobals.Category == "SCF" and
             EcceGlobals.Theory != "ROHF") or
            EcceGlobals.Category == "DFT" or
            EcceGlobals.Category == "MP" or
            EcceGlobals.Category == "CC" or
            EcceGlobals.Category == "CI"):
            algorithmChoice = ["DIIS",
                               "Iterative SCF",
                               "Quadratic"]
        elif (EcceGlobals.Category == "SCF" and
              EcceGlobals.Theory == "ROHF"):
            algorithmChoice = ["DIIS",
                               "Iterative SCF"]
        elif (EcceGlobals.Category == "SE"):
            if (EcceGlobals.Theory == "RMINDO3" or
                EcceGlobals.Theory == "ROMINDO3" or
                EcceGlobals.Theory == "UMINDO3" or
                EcceGlobals.Theory == "RMNDO" or
                EcceGlobals.Theory == "ROMNDO" or
                EcceGlobals.Theory == "UMNDO" or
                EcceGlobals.Theory == "RAM1" or
                EcceGlobals.Theory == "UAM1"):
                algorithmChoice = ["DIIS",
                                   "Iterative SCF"]
                algorithmDefault = 1
            else:
                algorithmChoice = ["Iterative SCF"]
        self.algorithm = EcceComboBox(self,
                                      choices = algorithmChoice,
                                      name = "ES.Theory.SCF.ConvergenceAlgorithm",
                                      default = algorithmDefault,
                                      label = "Algorithm:")
        scfSizer.AddWidget(self.algorithm)

        self.maxIterationsSpin = EcceSpinCtrl(self,
                                              hardRange = "[0..)",
                                              name = "ES.Theory.SCF.ConvergenceIterations",
                                              default = 64,
                                              label = "Max. Iterations:")
        scfSizer.AddWidget(self.maxIterationsSpin)

        levelSizer = EcceHBoxSizer()
        self.levelBox = EcceCheckBox(self,
                                     label = " Level Shift Size: ",
                                     name = "ES.Theory.SCF.LevelShift",
                                     default = False)
        levelSizer.AddWidget(self.levelBox)
        
        self.levelInput = EcceFloatInput(self,
                                         unit = "Hartree",
                                         name = "ES.Theory.SCF.LevelShiftSize",
                                         default = 0.1,
                                         hardRange = "[0..)",
                                         export = 1)
        levelSizer.Add(self.levelInput)
        scfSizer.AddWidget(levelSizer)
        self.panelSizer.Add(scfSizer)
        
        # DFT Options
        if EcceGlobals.Category == "DFT":
            dftSizer = EcceBoxSizer(self,
                                    label = "DFT Convergence",
                                    cols = 1)
            
            exchangeSizer = EcceLineLabelVBoxSizer(self,
                                         label = "Exchange-Correlation Functionals")

            #  ALPHABETICAL, except that "None" stays first: it is
            #  not a functional but the absence of one, and sorting it
            #  into the N's would bury it.
            #
            #  77 entries is well past the point where family grouping
            #  helps: a user looking for a named functional should not
            #  have to know whether Gaussian classes it as a hybrid, a
            #  range-separated hybrid or a double hybrid.
            #
            #  BOTH DEFAULTS ARE SELECTED BY NAME BELOW, not by literal
            #  indices. That is what makes reordering safe, and it also
            #  removes the standing hazard that every previous addition
            #  to this list had to be APPENDED rather than inserted --
            #  an index silently follows whatever lands in that slot.
            xcFuncChoice = [
                            "None",
                            "APF (hybrid)",
                            "APFD (hybrid)",
                            "B1B95 (hybrid)",
                            "B1LYP (hybrid)",
                            "B3LYP (hybrid)",
                            "B3P86 (hybrid)",
                            "B3PW91 (hybrid)",
                            "B97D (nonlocal)",
                            "B97D3 (nonlocal)",
                            "BB1K (hybrid)",
                            "BB95 (hybrid)",
                            "Becke Half and Half (hybrid)",
                            "Becke Half and LYP Half (hybrid)",
                            "Becke97 (1) (hybrid)",
                            "Becke97 (2) (hybrid)",
                            "Becke98 (hybrid)",
                            "BLYP (nonlocal)",
                            "BMK (hybrid)",
                            "BP86 (GGA)",
                            "CAM-B3LYP (range)",
                            "DSDPBEP86 (double-hybrid)",
                            "HCTH (nonlocal)",
                            "HCTH/147 (nonlocal)",
                            "HCTH/407 (nonlocal)",
                            "HCTH/93 (nonlocal)",
                            "HISSbPBE (range)",
                            "HSEH1PBE (range)",
                            "LC-wHPBE (range)",
                            "LC-wPBE (range)",
                            "M05 (hybrid)",
                            "M052X (hybrid)",
                            "M06 (hybrid)",
                            "M062X (hybrid)",
                            "M06HF (hybrid)",
                            "M06L (meta-GGA)",
                            "M08HX (hybrid)",
                            "M11 (range)",
                            "M11L (nonlocal)",
                            "MN12L (nonlocal)",
                            "MN12SX (range)",
                            "MN15 (hybrid)",
                            "MN15L (nonlocal)",
                            "MN15M11 (range)",
                            "MPW1K (hybrid)",
                            "MPW1LYP (hybrid)",
                            "MPW1PBE (hybrid)",
                            "MPW1PW91 (hybrid)",
                            "MPw3PBE (hybrid)",
                            "MPWPW91 (hybrid)",
                            "N12 (nonlocal)",
                            "N12SX (range)",
                            "O3LYP (hybrid)",
                            "OHSE1PBE (range)",
                            "OHSE2PBE (range)",
                            "OPBE (GGA)",
                            "PBE (GGA)",
                            "PBE0 (hybrid)",
                            "PBE0DH (double-hybrid)",
                            "PBE1PBE (hybrid)",
                            "PBEh1PBE (hybrid)",
                            "PBEQIDH (double-hybrid)",
                            "PW6B95 (hybrid)",
                            "PW6B95D3 (hybrid)",
                            "PW91PW91 (GGA)",
                            "SOGGA11 (nonlocal)",
                            "SOGGA11X (hybrid)",
                            "SVWN 1/RPA (local)",
                            "SVWN 5 (local)",
                            "tHCTH (nonlocal)",
                            "tHCTHhyb (hybrid)",
                            "TPSSh (hybrid)",
                            "VSXC (nonlocal)",
                            "wB97 (range)",
                            "wB97X (range)",
                            "wB97XD (range)",
                            "X3LYP (hybrid)"]
            #  PBE0 by name (was index 3, set by Andy in place of None).
            xcFuncDefault = xcFuncChoice.index("PBE0 (hybrid)")
            if EcceGlobals.ReactionStudyFlag != 0:
                #  Reaction studies default to M06L (was index 17).
                xcFuncDefault = xcFuncChoice.index("M06L (meta-GGA)")

            self.xcFunc = EcceComboBox(self,
                                       choices = xcFuncChoice,
                                       name = "ES.Theory.DFT.XCFunctionals",
                                       default = xcFuncDefault,
                                       label = "Combined XC:")
            if xcFuncDefault != 0:
                self.xcFunc.export = 1
            exchangeSizer.AddWidget(self.xcFunc)

            exFuncChoice = ["Slater (local)",
                            "X-Alpha (local)",
                            "Becke88 (nonlocal)",
                            "Perdew-Wang 91",
                            "Modified Perdew-Wang 91",
                            "Gill 96",
                            "PBE 96",
                            "OPTX",
                            "TPSS",
                            #  Was commented out with an "REvTPSS" spelling
                            #  the generator never had a live case for.  The
                            #  keyword is revTPSS, and Gaussian 16 echoes it
                            #  back on the SCF Done line, which is how these
                            #  were checked rather than by reading the manual:
                            #
                            #    E(RrevTPSS-revTPSS) = -75.2990044687
                            #    E(RrevTPSS-LYP)     = -75.2831736550
                            #    E(RrevTPSS-P86)     = -75.3163932200
                            #    E(RrevTPSS-PBE)     = -75.2873811492
                            #    E(RrevTPSS-VWN5)    = -75.6159196963
                            #    E(RB-revTPSS)       = -75.2933581789
                            #    E(RPBE-revTPSS)     = -75.2371756525
                            #    E(RTPSS-revTPSS)    = -75.3377718381
                            #
                            #  (water/STO-3G).  The correlation half was
                            #  already live in ai.gauss16 and offered by no
                            #  dialog -- a capability the UI could not reach,
                            #  which tests/dialogs has been reporting.
                            "RevTPSS",
                            "Becke89", #BRx -- no space: ai.gauss*.pm matches "Becke89"
                            "PKZB",
                            "wPBEh", #aka HSE
                            "PBEh" #1998 rev of PBE
                            ]
            self.exFunc = EcceComboBox(self,
                                       choices = exFuncChoice,
                                       name = "ES.Theory.DFT.ExchangeFunctionals",
                                       default = 0,
                                       label = "Exchange:",
                                       export = 1)
            exchangeSizer.AddWidget(self.exFunc)
            
            corrFuncChoice = ["VWN 5 (local)",
                              "VWN 1/RPA (local)",
                              "Perdew 1981 (local)",
                              "Lee-Yang-Parr (nonlocal)",
                              "Perdew 1986 (nonlocal)",
                              "Perdew 1991 (nonlocal)",
                              "Becke95 (nonlocal)",
                              "PBE 96 (nonlocal)",
                              "TPSS",
                              "RevTPSS",
                              "KCIS",
                              "BRC",
                              "PKZB"
                              ]
            self.corrFunc = EcceComboBox(self,
                                         choices = corrFuncChoice,
                                         name = "ES.Theory.DFT.CorrelationFunctionals",
                                         default = 0,
                                         label = "Correlation:",
                                         export = 1)
            exchangeSizer.AddWidget(self.corrFunc)

            dftSizer.AddWidget(exchangeSizer,
                               flag=EcceGlobals.FlagDefault|wx.EXPAND)
            
            gridOptChoice = ["Super Fine",
                             "Ultra Fine",
                             "Fine",
                             "Coarse"]
            self.gridOpt = EcceComboBox(self,
                                        choices = gridOptChoice,
                                        name = "ES.Theory.DFT.GridDensity",
                                        default = 1,
                                        label = "Grid Quality:")
            dftSizer.AddWidget(self.gridOpt)

            #  Was a single "Use GD3-BJ" checkbox, which emitted
            #  "empiricaldispersion=GD3-BJ" -- a spelling Gaussian rejects
            #  outright, so it never worked.  Gaussian takes three Grimme
            #  corrections and the Petersson-Frisch one; all four were run
            #  against the installed g16 before being offered here.
            #
            #  Named to match NWChem's dispersion control so the two codes
            #  read the same way.
            dispersionChoice = ["None",
                                "Grimme D2",
                                "Grimme D3",
                                "Grimme D3(BJ)",
                                "Petersson-Frisch"]
            self.dispersion = EcceComboBox(self,
                                           choices = dispersionChoice,
                                           name = "ES.Theory.DFT.Dispersion",
                                           default = dispersionChoice.index("None"),
                                           label = "Dispersion:",
                                           export = 1)
            dftSizer.AddWidget(self.dispersion)


            self.panelSizer.Add(dftSizer)

            self.addSolvationBox()

        # Coupled-cluster and CI: Gaussian supports SCRF for these, but for
        # CCSD/QCISD/CISD only as an external-iteration ENERGY -- there are
        # no analytic gradients, so no optimisations and no frequencies
        # (gaussian.com/scrf). Offering it for those runtypes would let a
        # user set up a job Gaussian cannot run, so it is offered only for
        # a single-point energy.
        if ((EcceGlobals.Category == "CC" or EcceGlobals.Category == "CI")
                and EcceGlobals.RunType == "Energy"):
            self.addSolvationBox()

        # Solvation for plain HF as well (issue #98). Gaussian's SCRF works
        # with HF -- "#p HF/6-31G* SCRF(PCM)" is an ordinary calculation --
        # and ai.gauss16's SCRFOptions is driven by UseSCRF/SCRF/Solvent,
        # none of which is theory-specific. It was simply never offered,
        # because the box lived inside the DFT and MP branches.
        if EcceGlobals.Category == "SCF":
            self.addSolvationBox()

        # THEORY OPTIONS MP
        if EcceGlobals.Category == "MP":
            mpSizer = EcceBoxSizer(self,
                                   label = "Theory Options - MP",
                                   cols = 2)

            mpOptChoice = ["Direct",
                           "Full-Direct",
                           "Semi-Direct",
                           "In Core"]
            self.mpOpt = EcceComboBox(self,
                                      choices = mpOptChoice,
                                      name = "ES.Theory.MP.Direct",
                                      default = 0,
                                      label = "Computed:")
            mpSizer.AddWidget(self.mpOpt)
            self.panelSizer.Add(mpSizer)
            self.addSolvationBox()            
        # THEORY OPTIONS CC
        if EcceGlobals.Category == "CC":
            ccSizer = EcceBoxSizer(self,
                                   label = "Theory Options - CC",
                                   cols = 2)

            if (EcceGlobals.RunType == "Energy" or
                EcceGlobals.RunType == "Vibration" or
                EcceGlobals.RunType == "Polarizability" or
                EcceGlobals.RunType == "Magnetic"):
                ccDEDefault = 1.0e-7
            else:
                ccDEDefault = 1.0e-8
            self.ccDEInput = EcceFloatInput(self,
                                            unit = "Hartree",
                                            name = "ES.Theory.CC.ConvergenceEnergy.Value",
                                            default = ccDEDefault,
                                            hardRange = "(0.0..)",
                                            softRange = "[1e-12..1e-2]",
                                            label = "Delta Energy:")
            ccSizer.AddWidget(self.ccDEInput)

            self.ccMaxSpin = EcceSpinCtrl(self,
                                          hardRange = "[0..)",
                                          name = "ES.Theory.CC.ConvergenceIterations",
                                          default = 50,
                                          label = "Max. Iterations:")
            ccSizer.AddWidget(self.ccMaxSpin)
            self.panelSizer.Add(ccSizer)

        # THEORY OPTIONS CI
        if EcceGlobals.Category == "CI":
            ciSizer = EcceBoxSizer(self,
                                   label = "Theory Options - CI",
                                   cols = 2)
            
            if (EcceGlobals.RunType == "Energy" or
                EcceGlobals.RunType == "Vibration" or
                EcceGlobals.RunType == "Polarizability" or
                EcceGlobals.RunType == "Magnetic"):
                ciDEDefault = 1.0e-7
            else:
                ciDEDefault = 1.0e-8
            self.ciDEInput = EcceFloatInput(self,
                                            unit = "Hartree",
                                            name = "ES.Theory.CI.ConvergenceEnergy.Value",
                                            default = ciDEDefault,
                                            hardRange = "(0.0..)",
                                            softRange = "[1e-12..1e-2]",
                                            label = "Delta Energy:")
            ciSizer.AddWidget(self.ciDEInput)

            self.ciMaxSpin = EcceSpinCtrl(self,
                                          hardRange = "[0..)",
                                          name = "ES.Theory.CI.ConvergenceIterations",
                                          default = 50,
                                          label = "Max. Iterations:")
            ciSizer.AddWidget(self.ciMaxSpin)

            self.ciStateSpin = EcceSpinCtrl(self,
                                            hardRange = "[1..)",
                                            name = "ES.Theory.CI.ConvergenceStates",
                                            default = 1,
                                            label = "States to Converge:")
            ciSizer.AddWidget(self.ciStateSpin)
            self.panelSizer.Add(ciSizer)

        # FROZEN CORE OPTIONS
        if (EcceGlobals.Category == "MP" or
            EcceGlobals.Category == "CC" or
            EcceGlobals.Category == "CI"):
            fzSizer = EcceBoxSizer(self,
                                   label = "Frozen Core Options",
                                   cols = 2)

            if (EcceGlobals.Theory != "RMP4(DQ)" and
                EcceGlobals.Theory != "UMP4(DQ)" and
                EcceGlobals.NumFrozenOrbs != -1):
                fzTogDefault = 1
            else:
                fzTogDefault = 0
            self.fzTog = EcceCheckBox(self,
                                      label = " Use Frozen Core Orbitals",
                                      name = "ES.Theory.UseFrozenCores",
                                      default = fzTogDefault,
                                      export = 1)
            fzSizer.AddWidget(self.fzTog)
            
            if (EcceGlobals.NumFrozenOrbs < 0):
              defFrozen = 0
            else:
              defFrozen = EcceGlobals.NumFrozenOrbs
            self.fzSpin = EcceSpinCtrl(self,
                                       hardRange = "[0..%i]" %
                                       EcceGlobals.NumOccupiedOrbs,
                                       name = "ES.Theory.CorrelOrb.FrozenCoreValue",
                                       default = defFrozen,
                                       label = "Freeze:",
                                       export = 1)
            fzSizer.AddWidget(self.fzSpin)

            self.exTog = EcceCheckBox(self,
                                      label = " Number to Exclude:",
                                      name = "ES.Theory.CorrelOrb.ExcludedVirtual",
                                      default = 0)
            fzSizer.AddWidget(self.exTog)

            if (EcceGlobals.NumVirtualOrbs < 0):
              maxExclude = 0
            else:
              maxExclude = EcceGlobals.NumVirtualOrbs
            self.exSpin = EcceSpinCtrl(self,
                                       hardRange = "[0..%i]" % maxExclude,
                                       name = "ES.Theory.CorrelOrb.ExcludedVirtualValue",
                                       default = 0,
                                       export = 1)
            fzSizer.AddWidget(self.exSpin)
            self.panelSizer.Add(fzSizer)

        # EXCITED STATES -- ai.gauss16 writes TD(...) or TDA(...) on the
        # route card.  SCF and DFT only; ROHF has no TD in Gaussian (the
        # input checker warns).
        if EcceGlobals.Category in ("SCF", "DFT"):
            tdSizer = EcceBoxSizer(self,
                                   label = "Excited States (TD-DFT)",
                                   cols = 2)
            self.useTDDFT = EcceCheckBox(self,
                                         label = " Calculate excited states",
                                         name = "ES.Theory.TDDFT.Use",
                                         default = False,
                                         export = 1)
            tdSizer.AddWidget(self.useTDDFT)
            self.tdRoots = EcceSpinCtrl(self,
                                        hardRange = "[1..)",
                                        name = "ES.Theory.TDDFT.NStates",
                                        default = 10,
                                        label = "Number of states:",
                                        export = 1)
            tdSizer.AddWidget(self.tdRoots)
            self.tdSpin = EcceComboBox(self,
                                       choices = ["Singlets",
                                                  "Triplets",
                                                  "Singlets and triplets"],
                                       name = "ES.Theory.TDDFT.Spin",
                                       default = 0,
                                       label = "Spin:",
                                       export = 1)
            tdSizer.AddWidget(self.tdSpin)
            self.tdTDA = EcceCheckBox(self,
                                      label = " Tamm-Dancoff approximation",
                                      name = "ES.Theory.TDDFT.TDA",
                                      default = False,
                                      export = 1)
            tdSizer.AddWidget(self.tdTDA)
            self.panelSizer.Add(tdSizer)

        #  -------------------------------------------------------------
        #  Additional route options (issue #113).
        #
        #  Gaussian lets a user build a non-standard functional by giving
        #  the exchange and correlation mixing parameters directly --
        #  IOp(3/74=), IOp(3/76=), IOp(3/77=), IOp(3/78=) -- which is how
        #  published reparameterisations are reproduced and how a
        #  functional Gaussian has no keyword for is run at all.  ECCE
        #  had no way to express that: every route-card token is
        #  generated from a controlled vocabulary.
        #
        #  This is deliberately ONE free-text field rather than a set of
        #  numeric mixing-parameter boxes.  A box per IOp would cover
        #  only the functional-definition case and would be a second
        #  hand-maintained copy of Gaussian's IOp table -- the two-lists
        #  bug this codebase has been bitten by repeatedly.  A verbatim
        #  passthrough has no list to drift from, and covers IOp plus
        #  everything else a user currently cannot ask for.
        #
        #  The cost is that it is outside the dialog/generator crosscheck
        #  tests/dialogs performs, by construction: a typo here becomes a
        #  Gaussian error rather than a caught mismatch.  That is the
        #  accepted trade for an explicitly expert control, and it is why
        #  the label says so.
        #
        #  ai.gauss16 appends the text LAST, after every generated token
        #  and after the MPW1K/BB1K IOp lines, so where it contradicts
        #  what the dialog generated it is Gaussian's last-wins ordering
        #  that decides -- and the user's text is the last word.
        #  -------------------------------------------------------------
        routeSizer = EcceBoxSizer(self,
                                  label = "Additional Route Options (expert)",
                                  cols = 1)
        self.routeOptions = EcceTextInput(self,
                                          size = (420, -1),
                                          name = "ES.Theory.AdditionalRouteOptions",
                                          default = "",
                                          label = "Append to route card:",
                                          export = 1,
                                          tip = "Text appended verbatim to the "
                                                "end of the Gaussian route card, "
                                                "e.g. IOp(3/76=1000002000). Not "
                                                "checked by ECCE.")
        routeSizer.AddWidget(self.routeOptions)
        self.panelSizer.Add(routeSizer)

        self.AddButtons()
        

    def addSolvationBox(self):
        """Build the SCRF solvation box.

        This was duplicated verbatim in the DFT and MP branches and absent
        everywhere else -- so a plain HF job had no solvation UI at all,
        even though Gaussian's SCRF works fine with HF and ai.gauss16's
        SCRFOptions is not theory-specific (issue #98). One copy, called
        from each branch that should offer it.
        """
        # Theory options solvation -CAO
        sovSizer = EcceBoxSizer(self,
                                label = "Solvation",
                                cols = 2)
        sovLeftSizer = EcceVBoxSizer()
        sovRightSizer = EcceVBoxSizer()


        # Use solvation
        self.useSCRF = EcceCheckBox(self, #useCosmo
                                     label = " Use SCRF",
                                     name = "ES.Theory.SCF.UseSCRF",
                                     default = False)
        sovLeftSizer.AddWidget(self.useSCRF,
                               border = EcceGlobals.BorderDefault)
        # SCRF type
        scrfChoice = ["PCM",
                      "CPCM",
                      "IPCM",
                      "SCIPCM",
                      "SMD",
                      "Dipole"]
        self.scrf = EcceComboBox(self,
                                    choices = scrfChoice,
                                    name = "ES.Theory.SCF.SCRF",
                                    label = "SCRF type:",
                                    default = 0)
        sovRightSizer.AddWidget(self.scrf,
                                border = EcceGlobals.BorderDefault)
        # Solvent type 
        solventChoice = ["Water",
                         "Acetonitrile",
                         "Methanol",
                         "Ethanol",
                         "Custom",
                         "1,4-Dioxane",
                         "methylcyclohexane",
                         "Benzene",
                         "Chloroform",
                         "Diethylether",
                         "Dichloromethane",
                         "Dichloroethane",
                         "Carbontetrachloride",
                         "Toluene",
                         "Chlorobenzene",
                         "Nitromethane",
                         "Heptane",
                         "Aniline",
                         "Acetone",
                         "Tetrahydrofuran",
                         "Dimethylsulfoxide",
                         "Argon",
                         "Krypton",
                         "Xenon",
                         "n-Octanol",
                         "1-Butanol",
                         "Cyclohexane",
                         "Isoquinoline",
                         "Quinoline",
							 "n,n-dimethylformamide",
                         ]
        self.solvent = EcceComboBox(self,
                                    choices = solventChoice,
                                    name = "ES.Theory.SCF.Solvent",
                                    label = "Solvent:",
                                    default = 0)
        sovRightSizer.AddWidget(self.solvent,
                                border = EcceGlobals.BorderDefault)

        self.scrfDielec = EcceFloatInput(self,
                                          default = 78.4,
                                          name = "ES.Theory.SCF.Dielectric",
                                          label = "Dielectric Constant:",
                                          hardRange = "(0..)")
        sovRightSizer.AddWidget(self.scrfDielec,
                                border = EcceGlobals.BorderDefault)

        # Written as Eps= and EpsInf=n^2 in Gaussian's Generic solvent input.
        self.scrfRefrac = EcceFloatInput(self,
                                          default = 1.4,
                                          name = "ES.Theory.SCF.RefractiveIndex",
                                          label = "Refractive index:",
                                          hardRange = "(0..)")
        sovRightSizer.AddWidget(self.scrfRefrac,
                                border = EcceGlobals.BorderDefault)

        sovSizer.AddWidget(sovLeftSizer,
                           flag = wx.ALL)
        sovSizer.AddWidget(sovRightSizer,
                           flag = wx.ALL)
        self.panelSizer.Add(sovSizer)
        # End theory options solvation -CAO

    def CheckDependency(self):
        try:
            self.memorySpin.Enable(self.memoryBox.GetValue())
        # wxPython Phoenix has no PyDeadObjectError (it was Classic-only);
        # using a dead C++ object raises a plain RuntimeError instead. The
        # old name made this except clause itself raise AttributeError the
        # moment the try body failed, which took the whole dialog down
        # during CheckDependency() -- ged03's Theory Details dialog could
        # not be opened at all. Found by tests/dialogs.
        except RuntimeError:
            print("Strange Error")

        if EcceGlobals.Category == "SCF":
            self.diskSpin.Enable(self.diskBox.GetValue())
        self.levelInput.Enable(self.levelBox.GetValue())
        if EcceGlobals.Category == "DFT":
            self.exFunc.Enable(not self.xcFunc.GetSelection())
            self.corrFunc.Enable(not self.xcFunc.GetSelection())

        if EcceGlobals.Category in ("SCF", "DFT"):
            useTD = self.useTDDFT.GetValue()
            self.tdRoots.Enable(useTD)
            self.tdSpin.Enable(useTD)
            self.tdTDA.Enable(useTD)

        # SCRF solvation -- CAO
        # Must list exactly the categories that call addSolvationBox()
        # above: naming one that does not build the widgets dereferences
        # attributes that do not exist and takes the whole dialog down --
        # which is precisely what ged03theory.py did (fixed separately).
        if (EcceGlobals.Category == "DFT" or EcceGlobals.Category == "MP" or
            EcceGlobals.Category == "SCF" or
            ((EcceGlobals.Category == "CC" or EcceGlobals.Category == "CI")
             and EcceGlobals.RunType == "Energy")):
            self.solvent.Enable(self.useSCRF.GetValue())
            self.scrf.Enable(self.useSCRF.GetValue())
            custom = (self.useSCRF.GetValue() and
                      self.solvent.GetValue() == "Custom")
            self.scrfDielec.Enable(custom)
            self.scrfRefrac.Enable(custom)
        # end SCRF

        if (EcceGlobals.Category == "MP" or
            EcceGlobals.Category == "CC" or
            EcceGlobals.Category == "CI"):
            self.fzTog.Enable(EcceGlobals.Theory != "RMP4(DQ)" and
                              EcceGlobals.Theory != "UMP4(DQ)" and
                              EcceGlobals.NumFrozenOrbs != -1)
            self.fzSpin.Enable(self.fzTog.GetValue())
            self.exSpin.Enable(self.exTog.GetValue())


frame = Ged16TheoryFrame(None,
                         title = "ECCE Gaussian-16 Editor: Theory Details",
                         app = app,
                         helpURL = "")
