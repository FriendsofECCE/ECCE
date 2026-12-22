from templates import *

# ECCE-MD "Runtype Details".  ai.eccemd converts the units of the labels to those of
# ecce-md (nm, ps).


class EcceMdRunTypeFrame(EcceFrame):
    def __init__(self, parent, title, app, helpURL=""):
        EcceFrame.__init__(self, parent, title)
        panel = EcceMdRunTypePanel(self, helpURL)
        self.Finalize()


class EcceMdRunTypePanel(EccePanel):
    def __init__(self, parent, helpURL):
        EccePanel.__init__(self, parent, helpURL)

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
            box2.AddWidget(wx.StaticText(self, label="The energy is minimised before the dynamics starts."))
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

    def CheckDependency(self):
        if EcceGlobals.RunType == "Molecular Dynamics":
            self.pressure.Enable(self.ensemble.GetValue() == "NPT")


frame = EcceMdRunTypeFrame(None,
                           title="ECCE-MD Editor: Runtype Details",
                           app=app,
                           helpURL="")
