from templates import *

# ECCE Quantum ESPRESSO "Runtype Details" dialog (phase 1 first cut),
# modeled on qeruntype's siblings mopacruntype.py / orcaruntype.py.
#
# QuantumESPRESSO.edml offers exactly one runtype, Energy, which maps to
# pw.x's calculation='scf'.  There is no Geometry, GeoVib, Vibration,
# Gradient or Car-Parrinello entry, deliberately:
#
#   * relax / vc-relax (ECCE's Geometry) are roadmap phases 3 and 4 --
#     they need the &IONS and &CELL namelists, an ATOMIC_POSITIONS
#     geometry-trace parser and a CELL_PARAMETERS per-step lattice
#     parser, each of which is its own set of Begin/Skip/End hazards.
#
#   * Vibration would need a THREE-executable chain (pw.x, then ph.x,
#     then dynmat.x, sharing prefix/outdir), which does not fit ECCE's
#     "one calculation, one input, one binary, one output" model at all
#     -- one <Input type="primary">, one parse stream, one .desc, and one
#     registered binary path per code.  See docs/QE_ROADMAP.md section
#     3.2.  MOPAC set the precedent for shipping a code without a
#     runtype its reduced scope cannot honestly support.
#
#   * A separate Gradient runtype would add nothing: forces on an scf run
#     are a single &CONTROL flag (tprnfor), which is a checkbox here.
#
# So what is left for this dialog is the two output requests that turn an
# scf run into something ECCE can extract properties from.  Both are real
# &CONTROL logicals, both verified accepted and honoured by the real
# Quantum ESPRESSO 6.7 binary at /usr/bin/pw.x.

NEB_RUNTYPES = ("Transition State (NEB)", "Transition State (NEB-CI)")


class QeRunTypeFrame(EcceFrame):
    def __init__(self, parent, title, app, helpURL=""):
        EcceFrame.__init__(self, parent, title)
        panel = QeRunTypePanel(self, helpURL)
        self.Finalize()


class QeRunTypePanel(EccePanel):
    def __init__(self, parent, helpURL):
        EccePanel.__init__(self, parent, helpURL)

        if EcceGlobals.RunType == "Energy":

            # tprnfor -- "Forces acting on atoms (cartesian axes,
            # Ry/au):".  Default ON: it costs almost nothing on top of an
            # scf run, and it is what feeds qe.desc's [EGRADVEC] entry
            # and so the gradient-vector 3-D overlay.  With it off, that
            # parse type simply never fires (which is correct, not a
            # bug -- but it means no forces anywhere in the results).
            propSizer = EcceBoxSizer(self, label="Properties", cols=1)
            self.printForces = EcceCheckBox(self,
                                            label=" Forces on atoms (tprnfor)",
                                            name="ES.Runtype.PW.PrintForces",
                                            default=True,
                                            export=1)
            propSizer.AddWidget(self.printForces)

            # tstress -- "total   stress  (Ry/bohr**3) ... P= ...".
            # Default OFF, and not because it is expensive (it is not for
            # an scf run) but because NOTHING IN ECCE CAN SHOW IT:
            # data/client/config/properties has no stress or pressure
            # property at all, so qe.desc declares no entry for the
            # block and the numbers would only ever be read by eye in the
            # output file.  The checkbox exists because reading them by
            # eye is a legitimate thing to want; adding a real stress
            # property is roadmap phase 4.
            self.printStress = EcceCheckBox(self,
                                            label=" Stress tensor (tstress)",
                                            name="ES.Runtype.PW.PrintStress",
                                            default=False,
                                            export=1)
            propSizer.AddWidget(self.printStress)
            self.panelSizer.Add(propSizer)

            # Same choices as eccepwruntype.dlg.  A second pw.x run in the
            # same job.
            bandSizer = EcceBoxSizer(self, label="Band Structure", cols=1)
            self.bands = EcceCheckBox(self,
                                      label=" Bands along a path",
                                      name="ES.Runtype.PW.Bands",
                                      default=False,
                                      export=1)
            bandSizer.AddWidget(self.bands)
            self.bandPath = EcceTextInput(self,
                                          name="ES.Runtype.PW.BandPath",
                                          default="",
                                          label="Path (empty: from the lattice):",
                                          export=1)
            bandSizer.AddWidget(self.bandPath)
            bandSizer.AddWidget(wx.StaticText(self, label=
                "A path of one's own: label and k1 k2 k3 in reciprocal lattice "
                "vectors,\nas in   L 0.5 0.5 0.5; G 0 0 0; X 0.5 0 0.5"))
            self.bandSteps = EcceSpinCtrl(self,
                                          hardRange="[1..)",
                                          softRange="[5..100]",
                                          name="ES.Runtype.PW.BandSteps",
                                          default=20,
                                          label="Points per line:",
                                          export=1)
            bandSizer.AddWidget(self.bandSteps)
            self.panelSizer.Add(bandSizer)

            # Also one more pw.x run; the parser makes the curve from its levels.
            dosSizer = EcceBoxSizer(self, label="Density of States", cols=1)
            self.dos = EcceCheckBox(self,
                                    label=" Density of states",
                                    name="ES.Runtype.PW.Dos",
                                    default=False,
                                    export=1)
            dosSizer.AddWidget(self.dos)
            self.dosGrid = EcceTextInput(self,
                                         name="ES.Runtype.PW.DosGrid",
                                         default="",
                                         label="k-point grid (empty: twice the SCF's):",
                                         export=1)
            dosSizer.AddWidget(self.dosGrid)
            self.dosWidth = EcceFloatInput(self,
                                           unit="eV",
                                           name="ES.Runtype.PW.DosWidth",
                                           default=0.0,
                                           hardRange="[0..)",
                                           softRange="[0..1]",
                                           label="Gaussian width (0: tetrahedra):",
                                           export=1)
            dosSizer.AddWidget(self.dosWidth)
            self.dosByElement = EcceCheckBox(self,
                                             label=" By element (runs projwfc.x)",
                                             name="ES.Runtype.PW.DosByElement",
                                             default=False,
                                             export=1)
            dosSizer.AddWidget(self.dosByElement)
            self.panelSizer.Add(dosSizer)

        elif EcceGlobals.RunType == "Geometry":

            # calculation='relax'.  Forces are NOT offered as a choice
            # here: pw.x needs them to move the ions, so ai.qe forces
            # tprnfor on for a relax whatever a checkbox said.  Offering
            # a control that is then overridden would be worse than
            # offering none.
            convSizer = EcceBoxSizer(self, label="Convergence", cols=1)

            # forc_conv_thr, in Ry/bohr.  pw.x's own default is 1.0d-3,
            # stated explicitly so the deck does not change meaning if
            # that default ever does.  Exposed because it is the single
            # knob that decides whether an optimisation finishes in six
            # steps or sixty.
            self.forceConv = EcceExpInput(self,
                                          unit="Ry/bohr",
                                          name="ES.Runtype.PW.ForcConvThr",
                                          default=1e-3,
                                          hardRange="(0..)",
                                          label="Force Convergence:",
                                          export=1)
            convSizer.AddWidget(self.forceConv)

            # nstep: pw.x defaults to 50 for relax.  A run that hits the
            # cap stops WITHOUT converging and still writes a final
            # geometry, which looks like success, so the value is worth
            # having in front of the user.
            self.maxSteps = EcceSpinCtrl(self,
                                         hardRange="[1..)",
                                         softRange="[1..500]",
                                         name="ES.Runtype.PW.NStep",
                                         default=50,
                                         label="Maximum Steps:",
                                         export=1)
            convSizer.AddWidget(self.maxSteps)
            self.panelSizer.Add(convSizer)

            # VARIABLE CELL. ECCE has no "vc-relax" runtype name -- its
            # runtype vocabulary is fixed (Energy, Geometry, Gradient,
            # Vibration, ...) -- so this is a property of the Geometry
            # runtype rather than a runtype of its own, which is also how
            # a user thinks about it: "optimise the cell as well".
            #
            # Without it LATTICEVEC extraction (qe.desc) would be
            # unreachable from the GUI, which is the dead-parser shape
            # ORCA's CHELPG was in: a correct parser for output no
            # generated deck could ever produce.
            cellSizer = EcceBoxSizer(self, label="Unit Cell", cols=1)
            self.optimizeCell = EcceCheckBox(self,
                                             label=" Optimize cell "
                                                   "(variable cell)",
                                             name="ES.Runtype.PW.OptimizeCell",
                                             default=False,
                                             export=1)
            cellSizer.AddWidget(self.optimizeCell)
            self.pressureConv = EcceFloatInput(self,
                                               unit="kbar",
                                               name="ES.Runtype.PW.PressureConv",
                                               default=0.5,
                                               hardRange="(0..)",
                                               softRange="[0.01..5]",
                                               label="Pressure Convergence:",
                                               export=1)
            cellSizer.AddWidget(self.pressureConv)
            self.panelSizer.Add(cellSizer)

        elif EcceGlobals.RunType == "Dynamics":

            # calculation='md', Born-Oppenheimer.  The time step is in fs
            # here; ai.qe converts it to the Rydberg atomic units pw.x wants.
            mdSizer = EcceBoxSizer(self, label="Molecular Dynamics", cols=1)
            self.mdTimeStep = EcceFloatInput(self,
                                             unit="fs",
                                             name="ES.Runtype.PW.MDTimeStep",
                                             default=1.0,
                                             hardRange="(0..)",
                                             softRange="[0.1..5]",
                                             label="Time Step:",
                                             export=1)
            mdSizer.AddWidget(self.mdTimeStep)
            self.mdSteps = EcceSpinCtrl(self,
                                        hardRange="[1..)",
                                        softRange="[1..100000]",
                                        name="ES.Runtype.PW.MDSteps",
                                        default=100,
                                        label="Number of Steps:",
                                        export=1)
            mdSizer.AddWidget(self.mdSteps)
            self.panelSizer.Add(mdSizer)

            tempSizer = EcceBoxSizer(self, label="Ion Temperature", cols=1)
            thermoChoice = ["Constant energy (no thermostat)",
                            "Constant energy, from an initial temperature",
                            "Berendsen thermostat",
                            "Andersen thermostat",
                            "Stochastic velocity rescaling (SVR)",
                            "Velocity rescaling"]
            self.thermostat = EcceComboBox(self,
                                           choices=thermoChoice,
                                           name="ES.Runtype.PW.IonThermostat",
                                           default=2,
                                           label="Control:",
                                           export=1)
            tempSizer.AddWidget(self.thermostat)
            self.mdTemperature = EcceFloatInput(self,
                                                unit="K",
                                                name="ES.Runtype.PW.MDTemperature",
                                                default=300.0,
                                                hardRange="(0..)",
                                                softRange="[1..3000]",
                                                label="Target and Starting Temperature:",
                                                export=1)
            tempSizer.AddWidget(self.mdTemperature)
            self.mdCoupling = EcceSpinCtrl(self,
                                           hardRange="[1..)",
                                           softRange="[1..1000]",
                                           name="ES.Runtype.PW.MDCouplingSteps",
                                           default=10,
                                           label="Coupling or Collision Period (steps):",
                                           export=1)
            tempSizer.AddWidget(self.mdCoupling)
            self.mdRescaleTol = EcceFloatInput(self,
                                               unit="K",
                                               name="ES.Runtype.PW.MDRescaleTol",
                                               default=100.0,
                                               hardRange="(0..)",
                                               label="Rescale when off by more than:",
                                               export=1)
            tempSizer.AddWidget(self.mdRescaleTol)
            self.panelSizer.Add(tempSizer)

        # neb.x.  Reactant, product and guess are picked in the Calculation Editor.
        elif EcceGlobals.RunType in NEB_RUNTYPES:
            nebSizer = EcceBoxSizer(self, label="Nudged Elastic Band", cols=1)
            self.nebImages = EcceSpinCtrl(self,
                                               hardRange="[1..)",
                                               softRange="[1..32]",
                                               name="ES.Runtype.NEB.Images",
                                               default=5,
                                               label="Images between the ends:",
                                               export=1)
            nebSizer.AddWidget(self.nebImages)
            self.nebPathThr = EcceFloatInput(self,
                                                  unit="eV/Angstrom",
                                                  hardRange="(0..)",
                                                  softRange="[0.01..0.5]",
                                                  name="ES.Runtype.PW.NebPathThr",
                                                  default=0.05,
                                                  label="Path Threshold:",
                                                  export=1)
            nebSizer.AddWidget(self.nebPathThr)
            self.nebSpringMax = EcceFloatInput(self,
                                                    unit="Ha/bohr^2",
                                                    hardRange="(0..)",
                                                    softRange="[0.01..1]",
                                                    name="ES.Runtype.PW.NebSpringMax",
                                                    default=0.1,
                                                    label="Largest spring constant:",
                                                    export=1)
            nebSizer.AddWidget(self.nebSpringMax)
            self.nebSpringMin = EcceFloatInput(self,
                                                    unit="Ha/bohr^2",
                                                    hardRange="(0..)",
                                                    softRange="[0.01..1]",
                                                    name="ES.Runtype.PW.NebSpringMin",
                                                    default=0.1,
                                                    label="Smallest spring constant:",
                                                    export=1)
            nebSizer.AddWidget(self.nebSpringMin)
            self.nebPreopt = EcceComboBox(self,
                                               choices=["Automatic", "Yes", "No"],
                                               name="ES.Runtype.NEB.PreoptEnds",
                                               default=0,
                                               label="Re-optimise the end points at this level:",
                                               export=1)
            nebSizer.AddWidget(self.nebPreopt)
            self.nebMax = EcceSpinCtrl(self,
                                            hardRange="[1..)",
                                            softRange="[1..1000]",
                                            name="ES.Runtype.NEB.MaxIter",
                                            default=100,
                                            label="Maximum Steps:",
                                            export=1)
            nebSizer.AddWidget(self.nebMax)
            self.panelSizer.Add(nebSizer)

        self.AddButtons()

    def CheckDependency(self):
        if EcceGlobals.RunType == "Energy":
            self.bandPath.Enable(self.bands.GetValue())
            self.bandSteps.Enable(self.bands.GetValue())
            self.dosGrid.Enable(self.dos.GetValue())
            self.dosWidth.Enable(self.dos.GetValue())
            self.dosByElement.Enable(self.dos.GetValue())
        if EcceGlobals.RunType == "Geometry":
            cell = self.optimizeCell.GetValue()
            self.pressureConv.Enable(cell)
            self.panelSizer.Show(self.pressureConv, cell, recursive=True)
            self.Layout()
        if EcceGlobals.RunType == "Dynamics":
            c = self.thermostat.GetValue()
            self.mdTemperature.Enable(not c.startswith("Constant energy (no"))
            self.mdCoupling.Enable(c.startswith(("Berendsen", "Andersen",
                                                 "Stochastic")))
            self.mdRescaleTol.Enable(c.startswith("Velocity"))


frame = QeRunTypeFrame(None,
                       title="ECCE Quantum ESPRESSO Editor: Runtype Details",
                       app=app,
                       helpURL="")
