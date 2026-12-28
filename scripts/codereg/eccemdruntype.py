from templates import *

# ECCE-MD "Runtype Details".  ai.eccemd converts the units of the labels to those of
# ecce-md (nm, ps).

BEADS = ("KremerGrest", "CookeLipid")


class EcceMdRunTypeFrame(EcceFrame):
    def __init__(self, parent, title, app, helpURL=""):
        EcceFrame.__init__(self, parent, title)
        panel = EcceMdRunTypePanel(self, helpURL)
        self.Finalize()


class EcceMdRunTypePanel(EccePanel):
    def __init__(self, parent, helpURL):
        EccePanel.__init__(self, parent, helpURL)

        if EcceGlobals.Theory == "KremerGrest":
            box = EcceBoxSizer(self, label="Molecular Dynamics (reduced units)", cols=1)
            self.temperature = EcceFloatInput(self,
                                              name="ES.Runtype.ECCEMD.ReducedTemperature",
                                              default=1.0,
                                              hardRange="(0..)",
                                              softRange="[0.1..5]",
                                              label="Temperature (epsilon/k):",
                                              export=1)
            box.AddWidget(self.temperature)
            self.timeStep = EcceFloatInput(self,
                                           name="ES.Runtype.ECCEMD.ReducedTimeStep",
                                           default=0.005,
                                           hardRange="(0..)",
                                           softRange="[0.001..0.01]",
                                           label="Time step (tau):",
                                           export=1)
            box.AddWidget(self.timeStep)
            self.steps = EcceSpinCtrl(self,
                                      name="ES.Runtype.ECCEMD.Steps",
                                      default=50000,
                                      hardRange="[10..)",
                                      softRange="[1000..10000000]",
                                      label="Steps:",
                                      export=1)
            box.AddWidget(self.steps)
            self.tempDamp = EcceFloatInput(self,
                                           name="ES.Runtype.ECCEMD.ReducedDamp",
                                           default=2.0,
                                           hardRange="(0..)",
                                           softRange="[0.5..100]",
                                           label="Langevin thermostat time (tau):",
                                           export=1)
            box.AddWidget(self.tempDamp)
            self.thermoEvery = EcceSpinCtrl(self,
                                            name="ES.Runtype.ECCEMD.ThermoEvery",
                                            default=100,
                                            hardRange="[1..)",
                                            softRange="[1..100000]",
                                            label="Energies every (steps):",
                                            export=1)
            box.AddWidget(self.thermoEvery)
            self.frameEvery = EcceSpinCtrl(self,
                                           name="ES.Runtype.ECCEMD.FrameEvery",
                                           default=500,
                                           hardRange="[1..)",
                                           softRange="[1..100000]",
                                           label="Trajectory frame every (steps):",
                                           export=1)
            box.AddWidget(self.frameEvery)
            self.seed = EcceSpinCtrl(self,
                                     name="ES.Runtype.ECCEMD.Seed",
                                     default=1,
                                     hardRange="[1..)",
                                     softRange="[1..1000000]",
                                     label="Random seed:",
                                     export=1)
            box.AddWidget(self.seed)
            box.AddWidget(wx.StaticText(self, label="The averages leave out the first fifth of the steps."))
            self.panelSizer.Add(box)
            self.AddButtons()
            return
        if EcceGlobals.Theory == "CookeLipid":
            box = EcceBoxSizer(self, label="Molecular Dynamics (reduced units)", cols=1)
            self.temperature = EcceFloatInput(self,
                                              name="ES.Runtype.ECCEMD.ReducedTemperature",
                                              default=1.1,
                                              hardRange="(0..)",
                                              softRange="[0.1..5]",
                                              label="Temperature (epsilon/k):",
                                              export=1)
            box.AddWidget(self.temperature)
            self.timeStep = EcceFloatInput(self,
                                           name="ES.Runtype.ECCEMD.ReducedTimeStep",
                                           default=0.005,
                                           hardRange="(0..)",
                                           softRange="[0.001..0.01]",
                                           label="Time step (tau):",
                                           export=1)
            box.AddWidget(self.timeStep)
            self.steps = EcceSpinCtrl(self,
                                      name="ES.Runtype.ECCEMD.Steps",
                                      default=50000,
                                      hardRange="[10..)",
                                      softRange="[1000..10000000]",
                                      label="Steps:",
                                      export=1)
            box.AddWidget(self.steps)
            self.tempDamp = EcceFloatInput(self,
                                           name="ES.Runtype.ECCEMD.ReducedDamp",
                                           default=2.0,
                                           hardRange="(0..)",
                                           softRange="[0.5..100]",
                                           label="Langevin thermostat time (tau):",
                                           export=1)
            box.AddWidget(self.tempDamp)
            self.thermoEvery = EcceSpinCtrl(self,
                                            name="ES.Runtype.ECCEMD.ThermoEvery",
                                            default=100,
                                            hardRange="[1..)",
                                            softRange="[1..100000]",
                                            label="Energies every (steps):",
                                            export=1)
            box.AddWidget(self.thermoEvery)
            self.frameEvery = EcceSpinCtrl(self,
                                           name="ES.Runtype.ECCEMD.FrameEvery",
                                           default=500,
                                           hardRange="[1..)",
                                           softRange="[1..100000]",
                                           label="Trajectory frame every (steps):",
                                           export=1)
            box.AddWidget(self.frameEvery)
            self.seed = EcceSpinCtrl(self,
                                     name="ES.Runtype.ECCEMD.Seed",
                                     default=1,
                                     hardRange="[1..)",
                                     softRange="[1..1000000]",
                                     label="Random seed:",
                                     export=1)
            box.AddWidget(self.seed)
            box.AddWidget(wx.StaticText(self, label="The averages leave out the first fifth of the steps."))
            self.panelSizer.Add(box)
            self.AddButtons()
            return

        if EcceGlobals.RunType == "Geometry":
            box1 = EcceBoxSizer(self, label="Minimisation", cols=1)
            self.forceTolerance = EcceFloatInput(self,
                                                 unit="kJ/mol/nm",
                                                 name="ES.Runtype.ECCEMD.ForceTolerance",
                                                 default=10.0,
                                                 hardRange="(0..)",
                                                 softRange="[0.001..1000]",
                                                 label="Largest force allowed:",
                                                 export=1)
            box1.AddWidget(self.forceTolerance)
            self.maxSteps = EcceSpinCtrl(self,
                                         name="ES.Runtype.ECCEMD.MaxSteps",
                                         default=5000,
                                         hardRange="[1..)",
                                         softRange="[1..100000]",
                                         label="Maximum steps:",
                                         export=1)
            box1.AddWidget(self.maxSteps)
            self.panelSizer.Add(box1)

        if EcceGlobals.RunType == "Molecular Dynamics":
            box1 = EcceBoxSizer(self, label="Stages before production", cols=1)
            self.stageMinimise = EcceCheckBox(self,
                                              name="ES.Runtype.ECCEMD.StageMinimise",
                                              default=True,
                                              label=" Minimisation",
                                              export=1)
            box1.AddWidget(self.stageMinimise)
            self.maxSteps = EcceSpinCtrl(self,
                                         name="ES.Runtype.ECCEMD.MaxSteps",
                                         default=5000,
                                         hardRange="[1..)",
                                         softRange="[1..100000]",
                                         label="Maximum steps:",
                                         export=1)
            box1.AddWidget(self.maxSteps)
            self.stageEquilibrate = EcceCheckBox(self,
                                                 name="ES.Runtype.ECCEMD.StageEquilibrate",
                                                 default=True,
                                                 label=" Equilibration",
                                                 export=1)
            box1.AddWidget(self.stageEquilibrate)
            self.equilibrationEnsemble = EcceComboBox(self,
                                                      choices=["NVT", "NPT"],
                                                      name="ES.Runtype.ECCEMD.EquilibrationEnsemble",
                                                      default=0,
                                                      label="Equilibration ensemble:",
                                                      export=1)
            box1.AddWidget(self.equilibrationEnsemble)
            self.equilibrationSteps = EcceSpinCtrl(self,
                                                   name="ES.Runtype.ECCEMD.EquilibrationSteps",
                                                   default=0,
                                                   hardRange="[0..)",
                                                   softRange="[0..10000000]",
                                                   label="Equilibration steps (0: a fifth of the run):",
                                                   export=1)
            box1.AddWidget(self.equilibrationSteps)
            box1.AddWidget(wx.StaticText(self, label="The averages are of the production only."))
            self.panelSizer.Add(box1)

            box2 = EcceBoxSizer(self, label="Molecular Dynamics", cols=1)
            self.ensemble = EcceComboBox(self,
                                         choices=["NVE", "NVT", "NPT"],
                                         name="ES.Runtype.ECCEMD.Ensemble",
                                         default=1,
                                         label="Ensemble:",
                                         export=1)
            box2.AddWidget(self.ensemble)
            self.temperature = EcceFloatInput(self,
                                              unit="K",
                                              name="ES.Runtype.ECCEMD.Temperature",
                                              default=300.0,
                                              hardRange="[0..)",
                                              softRange="[1..3000]",
                                              label="Temperature (NVE: at the start):",
                                              export=1)
            box2.AddWidget(self.temperature)
            self.pressure = EcceFloatInput(self,
                                           unit="bar",
                                           name="ES.Runtype.ECCEMD.Pressure",
                                           default=1.0,
                                           label="Pressure:",
                                           export=1)
            box2.AddWidget(self.pressure)
            self.timeStep = EcceFloatInput(self,
                                           unit="fs",
                                           name="ES.Runtype.ECCEMD.TimeStep",
                                           default=2.0,
                                           hardRange="(0..)",
                                           softRange="[0.1..5]",
                                           label="Time step:",
                                           export=1)
            box2.AddWidget(self.timeStep)
            self.steps = EcceSpinCtrl(self,
                                      name="ES.Runtype.ECCEMD.Steps",
                                      default=50000,
                                      hardRange="[1..)",
                                      softRange="[100..10000000]",
                                      label="Steps:",
                                      export=1)
            box2.AddWidget(self.steps)
            self.panelSizer.Add(box2)

        if EcceGlobals.RunType == "Molecular Dynamics":
            box3 = EcceBoxSizer(self, label="Output", cols=1)
            self.thermoEvery = EcceSpinCtrl(self,
                                            name="ES.Runtype.ECCEMD.ThermoEvery",
                                            default=100,
                                            hardRange="[1..)",
                                            softRange="[1..100000]",
                                            label="Energies every (steps):",
                                            export=1)
            box3.AddWidget(self.thermoEvery)
            self.frameEvery = EcceSpinCtrl(self,
                                           name="ES.Runtype.ECCEMD.FrameEvery",
                                           default=500,
                                           hardRange="[1..)",
                                           softRange="[1..100000]",
                                           label="Trajectory frame every (steps):",
                                           export=1)
            box3.AddWidget(self.frameEvery)
            self.panelSizer.Add(box3)

        box4 = EcceBoxSizer(self, label="Random Numbers", cols=1)
        self.seed = EcceSpinCtrl(self,
                                 name="ES.Runtype.ECCEMD.Seed",
                                 default=1,
                                 hardRange="[1..)",
                                 softRange="[1..1000000]",
                                 label="Random seed:",
                                 export=1)
        box4.AddWidget(self.seed)
        self.panelSizer.Add(box4)

        self.AddButtons()

    def OnChanges(self, event):
        # A density is only settled at constant pressure.  On an edit only, so
        # that a stored choice stays.
        swapped = False
        if (event is not None and EcceGlobals.Theory not in BEADS and EcceGlobals.RunType == "Molecular Dynamics" and
                event.GetEventObject() is self.ensemble):
            wanted = "NPT" if self.ensemble.GetValue() == "NPT" else "NVT"
            swapped = self.equilibrationEnsemble.GetValue() != wanted
            if swapped:
                self.equilibrationEnsemble.SetValue(wanted)
        EccePanel.OnChanges(self, event)
        if swapped:
            e = wx.CommandEvent()
            e.SetEventObject(self.equilibrationEnsemble)
            EccePanel.OnChanges(self, e)

    def CheckDependency(self):
        """Greys and folds the stage rows as md_runcontrol.dlgi does."""
        if EcceGlobals.Theory not in BEADS and EcceGlobals.RunType == "Molecular Dynamics":
            settling = self.stageEquilibrate.GetValue()

            def rows(on, *widgets):
                for widget in widgets:
                    widget.Enable(on)
                    self.panelSizer.Show(widget, on, recursive=True)

            rows(self.stageMinimise.GetValue(), self.maxSteps)
            rows(settling, self.equilibrationEnsemble, self.equilibrationSteps)
            self.pressure.Enable(self.ensemble.GetValue() == "NPT" or
                                 (settling and self.equilibrationEnsemble.GetValue() == "NPT"))


frame = EcceMdRunTypeFrame(None,
                           title="ECCE-MD Editor: Runtype Details",
                           app=app,
                           helpURL="")
