from templates import *

# ECCE-QM "Runtype Details" dialog.  Every run type has the Localised
# orbitals tick (it is about what the run produces, so it is not a theory
# choice; the key keeps its ES.Theory name so stored calculations reopen with
# their setting).  The frequency run types add Raman activities, which cost
# about seven times the frequency run (the polarisability at every displaced
# geometry).  ai.ecceqm turns the settings into the engine's `raman` and
# `localise` keywords.


class EcceqmRunTypeFrame(EcceFrame):
    def __init__(self, parent, title, app, helpURL=""):
        EcceFrame.__init__(self, parent, title)
        panel = EcceqmRunTypePanel(self, helpURL)
        self.Finalize()


TS_RUNTYPES = ("Transition State (Opt-TS)", "Transition State (Two Ends)")
REFINE_RUNTYPES = ("Refine Ensemble (Energy)", "Refine Ensemble (Geometry)")


class EcceqmRunTypePanel(EccePanel):
    def __init__(self, parent, helpURL):
        EccePanel.__init__(self, parent, helpURL)

        if (EcceGlobals.RunType == "Vibration" or
                EcceGlobals.RunType == "GeoVib" or
                EcceGlobals.RunType in TS_RUNTYPES):
            vibSizer = EcceBoxSizer(self, label="Frequencies", cols=1)
            self.useRaman = EcceCheckBox(self,
                                         label=" Raman activities (about 7 times the cost)",
                                         name="ES.Runtype.Vibration.UseRaman",
                                         default=False,
                                         export=1)
            vibSizer.AddWidget(self.useRaman)
            self.panelSizer.Add(vibSizer)

        if EcceGlobals.RunType in ("Geometry", "GeoVib", "Refine Ensemble (Geometry)") + TS_RUNTYPES:
            optSizer = EcceBoxSizer(self, label="Geometry Steps", cols=1)
            #  In a scan the limit holds for each point.
            optSizer.AddWidget(EcceSpinCtrl(self,
                                            hardRange="[1..)",
                                            softRange="[1..1000]",
                                            name="ES.Runtype.ECCEQM.MaxSteps",
                                            default=100,
                                            label="Max. geometry steps:",
                                            export=1))
            self.panelSizer.Add(optSizer)

        if EcceGlobals.RunType == "Transition State (Opt-TS)":
            tsSizer = EcceBoxSizer(self, label="Saddle-Point Search", cols=1)
            #  0 follows the lowest mode first, the engine's default.
            self.tsMode = EcceSpinCtrl(self,
                                       hardRange="[0..)",
                                       softRange="[0..30]",
                                       name="ES.Runtype.TS.Mode",
                                       default=0,
                                       label="Start along mode n (0: lowest):",
                                       export=1)
            tsSizer.AddWidget(self.tsMode)
            self.tsFollow = EcceTextInput(self,
                                          size=(160, -1),
                                          name="ES.Runtype.TS.Follow",
                                          default="",
                                          label="Start along the mode that moves (empty: none):",
                                          tip="bond 1 2, angle 1 2 3 or torsion 1 2 3 4 "
                                              "(atom numbers as in the Builder)",
                                          export=1)
            tsSizer.AddWidget(self.tsFollow)
            #  0 leaves it to the engine: every step when the Hessian is
            #  analytic, otherwise only when the updated one loses its
            #  negative curvature.
            self.tsHessEvery = EcceSpinCtrl(self,
                                            hardRange="[0..)",
                                            softRange="[0..20]",
                                            name="ES.Runtype.TS.HessianEvery",
                                            default=0,
                                            label="New Hessian every n steps (0: automatic):",
                                            export=1)
            tsSizer.AddWidget(self.tsHessEvery)
            self.panelSizer.Add(tsSizer)

        if EcceGlobals.RunType in REFINE_RUNTYPES:
            refineSizer = EcceBoxSizer(self, label="Refine Ensemble", cols=1)
            #  Empty keeps every member; the window is on the members' source energies.
            refineSizer.AddWidget(EcceTextInput(self,
                                                size=(160, -1),
                                                name="ES.Runtype.ECCEQM.RefineWindow",
                                                default="",
                                                label="Energy window (kJ/mol, empty: all members):",
                                                export=1))
            self.panelSizer.Add(refineSizer)

        if EcceGlobals.RunType == "Transition State (Two Ends)":
            endsSizer = EcceBoxSizer(self, label="Search from Reactant and Product", cols=1)
            endsSizer.AddWidget(EcceSpinCtrl(self,
                                             hardRange="[3..51]",
                                             softRange="[3..51]",
                                             name="ES.Runtype.TS.Images",
                                             default=9,
                                             label="Points on the path (no TS guess):",
                                             export=1))
            endsSizer.AddWidget(EcceSpinCtrl(self,
                                             hardRange="[0..)",
                                             softRange="[0..20]",
                                             name="ES.Runtype.TS.HessianEvery",
                                             default=0,
                                             label="New Hessian every n steps (0: automatic):",
                                             export=1))
            self.panelSizer.Add(endsSizer)

        if EcceGlobals.RunType == "IRC":
            ircSizer = EcceBoxSizer(self, label="Reaction Path", cols=1)
            self.ircSteps = EcceSpinCtrl(self,
                                         hardRange="[0..)",
                                         softRange="[0..500]",
                                         name="ES.Runtype.IRC.MaximumStepsValue",
                                         default=0,
                                         label="Max points per direction (0: automatic):",
                                         export=1)
            ircSizer.AddWidget(self.ircSteps)
            #  The step is a real number; a spin control takes whole numbers only.
            self.ircSize = EcceFloatInput(self,
                                        hardRange="(0..)",
                                        softRange="[0.02..0.5]",
                                        name="ES.Runtype.IRC.StepSize",
                                        default=0.1,
                                        label="Step (bohr*sqrt(amu)):",
                                        export=1)
            ircSizer.AddWidget(self.ircSize)
            self.ircDirection = EcceComboBox(self,
                                             choices=["Both", "Forward", "Backward"],
                                             name="ES.Runtype.IRC.Direction",
                                             default=0,
                                             label="Direction:",
                                             export=1)
            ircSizer.AddWidget(self.ircDirection)
            #  0 keeps the Hessian from the transition state, updated each step.
            self.ircHessEvery = EcceSpinCtrl(self,
                                             hardRange="[0..)",
                                             softRange="[0..50]",
                                             name="ES.Runtype.IRC.HessianEvery",
                                             default=0,
                                             label="New Hessian every n points (0: never):",
                                             export=1)
            ircSizer.AddWidget(self.ircHessEvery)
            self.panelSizer.Add(ircSizer)

        if EcceGlobals.RunType in ("Geometry", "IRC"):
            ptSizer = EcceBoxSizer(self, label="Scan and Reaction Path Points", cols=1)
            ptSizer.AddWidget(EcceCheckBox(
                self, label=" Store orbitals at every point (off: smaller output, no orbitals per point)",
                name="ES.Runtype.PointOrbitals", default=True, export=1))
            self.panelSizer.Add(ptSizer)

        if EcceGlobals.RunType == "Energy":
            cpSizer = EcceBoxSizer(self, label="Counterpoise Correction", cols=1)
            self.useCp = EcceCheckBox(self,
                                      label=" Counterpoise correction (structure with 2 or more fragments)",
                                      name="ES.Runtype.Counterpoise",
                                      default=False,
                                      export=1)
            cpSizer.AddWidget(self.useCp)
            self.cpOwn = EcceCheckBox(self,
                                      label=" Monomers in their own basis too (raw energy and BSSE)",
                                      name="ES.Runtype.CounterpoiseOwn",
                                      default=False,
                                      export=1)
            cpSizer.AddWidget(self.cpOwn)
            self.panelSizer.Add(cpSizer)

        locSizer = EcceBoxSizer(self, label="Orbitals", cols=1)
        locSizer.AddWidget(EcceCheckBox(
            self, label=" Localised orbitals (bonds and lone pairs, same set for each spin)",
            name="ES.Theory.ECCEQM.Localise", default=True, export=1))
        self.panelSizer.Add(locSizer)

        self.AddButtons()
        self.msg.Hide()

    def CheckDependency(self):
        if EcceGlobals.RunType == "Energy":
            self.cpOwn.Enable(self.useCp.GetValue())


frame = EcceqmRunTypeFrame(None,
                           title="ECCE-QM Editor: Runtype Details",
                           app=app,
                           helpURL="")
