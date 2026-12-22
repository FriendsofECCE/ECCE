from templates import *

# LAMMPS "Runtype Details".  Every quantity is in the unit its label names;
# ai.lammps converts to the unit style of Theory Details.


class LammpsRunTypeFrame(EcceFrame):
    def __init__(self, parent, title, app, helpURL=""):
        EcceFrame.__init__(self, parent, title)
        panel = LammpsRunTypePanel(self, helpURL)
        self.Finalize()


class LammpsRunTypePanel(EccePanel):
    def __init__(self, parent, helpURL):
        EccePanel.__init__(self, parent, helpURL)

        if EcceGlobals.RunType == "Geometry":
            minSizer = EcceBoxSizer(self, label="Minimisation", cols=1)
            self.minimizer = EcceComboBox(self,
                                          choices=["cg", "sd", "fire"],
                                          name="ES.Runtype.LAMMPS.Minimizer",
                                          default=0,
                                          label="Minimiser:",
                                          export=1)
            minSizer.AddWidget(self.minimizer)
            self.relaxCell = EcceCheckBox(self,
                                          name="ES.Runtype.LAMMPS.RelaxCell",
                                          default=False,
                                          label=" Relax the cell as well as the atoms",
                                          export=1)
            minSizer.AddWidget(self.relaxCell)
            self.minPressure = EcceFloatInput(self,
                                              unit="bar",
                                              name="ES.Runtype.LAMMPS.MinPressure",
                                              default=0.0,
                                              label="External pressure:",
                                              export=1)
            minSizer.AddWidget(self.minPressure)
            self.cellShape = EcceComboBox(self,
                                          choices=["isotropic", "anisotropic", "triclinic"],
                                          name="ES.Runtype.LAMMPS.CellShape",
                                          default=0,
                                          label="Cell changes:",
                                          export=1)
            minSizer.AddWidget(self.cellShape)
            self.energyTol = EcceExpInput(self,
                                          name="ES.Runtype.LAMMPS.EnergyTolerance",
                                          default=1e-08,
                                          hardRange="[0..)",
                                          label="Energy tolerance (relative):",
                                          export=1)
            minSizer.AddWidget(self.energyTol)
            self.forceTol = EcceExpInput(self,
                                         unit="kcal/mol/A",
                                         name="ES.Runtype.LAMMPS.ForceTolerance",
                                         default=0.0001,
                                         hardRange="[0..)",
                                         label="Force tolerance:",
                                         export=1)
            minSizer.AddWidget(self.forceTol)
            self.maxSteps = EcceSpinCtrl(self,
                                         name="ES.Runtype.LAMMPS.MaxSteps",
                                         default=5000,
                                         hardRange="[1..)",
                                         softRange="[1..100000]",
                                         label="Maximum steps:",
                                         export=1)
            minSizer.AddWidget(self.maxSteps)
            self.panelSizer.Add(minSizer)

        if EcceGlobals.Theory == "KremerGrest":
            beadSizer = EcceBoxSizer(self, label="Molecular Dynamics (reduced units)", cols=1)
            self.temperature = EcceFloatInput(self,
                                              name="ES.Runtype.LAMMPS.ReducedTemperature",
                                              default=1.0,
                                              hardRange="(0..)",
                                              softRange="[0.1..5]",
                                              label="Temperature (epsilon/k):",
                                              export=1)
            beadSizer.AddWidget(self.temperature)
            self.timeStep = EcceFloatInput(self,
                                           name="ES.Runtype.LAMMPS.ReducedTimeStep",
                                           default=0.01,
                                           hardRange="(0..)",
                                           softRange="[0.001..0.015]",
                                           label="Time step (tau):",
                                           export=1)
            beadSizer.AddWidget(self.timeStep)
            self.steps = EcceSpinCtrl(self,
                                      name="ES.Runtype.LAMMPS.Steps",
                                      default=10000,
                                      hardRange="[1..)",
                                      softRange="[100..10000000]",
                                      label="Steps:",
                                      export=1)
            beadSizer.AddWidget(self.steps)
            self.tempDamp = EcceFloatInput(self,
                                           name="ES.Runtype.LAMMPS.ReducedDamp",
                                           default=2.0,
                                           hardRange="(0..)",
                                           softRange="[0.5..100]",
                                           label="Langevin thermostat time (tau):",
                                           export=1)
            beadSizer.AddWidget(self.tempDamp)
            self.seed = EcceSpinCtrl(self,
                                     name="ES.Runtype.LAMMPS.Seed",
                                     default=12345,
                                     hardRange="[1..)",
                                     softRange="[1..1000000]",
                                     label="Random seed:",
                                     export=1)
            beadSizer.AddWidget(self.seed)
            self.panelSizer.Add(beadSizer)

        elif EcceGlobals.RunType == "Molecular Dynamics":
            # ReaxFF has a key of its own: 1 fs kept from another theory would break the run.
            reactive = EcceGlobals.Theory == "ReaxFF"
            timeSizer = EcceBoxSizer(self, label="Time", cols=1)
            self.timeStep = EcceFloatInput(self,
                                           unit="fs",
                                           name="ES.Runtype.LAMMPS." + ("ReactiveTimeStep" if reactive else "TimeStep"),
                                           default=0.25 if reactive else 1.0,
                                           hardRange="(0..)",
                                           softRange="[0.05..0.5]" if reactive else "[0.1..5]",
                                           label="Time step:",
                                           export=1)
            timeSizer.AddWidget(self.timeStep)
            self.panelSizer.Add(timeSizer)
            mdSizer = EcceBoxSizer(self, label="Molecular Dynamics", cols=1)
            self.ensemble = EcceComboBox(self,
                                         choices=["NVE", "NVT", "NPT"],
                                         name="ES.Runtype.LAMMPS.Ensemble",
                                         default=1,
                                         label="Ensemble:",
                                         export=1)
            mdSizer.AddWidget(self.ensemble)
            self.temperature = EcceFloatInput(self,
                                              unit="K",
                                              name="ES.Runtype.LAMMPS.Temperature",
                                              default=300.0,
                                              hardRange="[0..)",
                                              softRange="[1..3000]",
                                              label="Temperature (NVE: at the start):",
                                              export=1)
            mdSizer.AddWidget(self.temperature)
            self.steps = EcceSpinCtrl(self,
                                      name="ES.Runtype.LAMMPS.Steps",
                                      default=10000,
                                      hardRange="[1..)",
                                      softRange="[100..10000000]",
                                      label="Steps:",
                                      export=1)
            mdSizer.AddWidget(self.steps)
            self.tempDamp = EcceFloatInput(self,
                                           unit="fs",
                                           name="ES.Runtype.LAMMPS.TempDamp",
                                           default=100.0,
                                           hardRange="(0..)",
                                           softRange="[10..10000]",
                                           label="Thermostat time:",
                                           export=1)
            mdSizer.AddWidget(self.tempDamp)
            self.pressure = EcceFloatInput(self,
                                           unit="bar",
                                           name="ES.Runtype.LAMMPS.Pressure",
                                           default=1.0,
                                           label="Pressure:",
                                           export=1)
            mdSizer.AddWidget(self.pressure)
            self.pressDamp = EcceFloatInput(self,
                                            unit="fs",
                                            name="ES.Runtype.LAMMPS.PressDamp",
                                            default=1000.0,
                                            hardRange="(0..)",
                                            softRange="[100..100000]",
                                            label="Barostat time:",
                                            export=1)
            mdSizer.AddWidget(self.pressDamp)
            self.cellShape = EcceComboBox(self,
                                          choices=["isotropic", "anisotropic", "triclinic"],
                                          name="ES.Runtype.LAMMPS.CellShape",
                                          default=0,
                                          label="Cell changes:",
                                          export=1)
            mdSizer.AddWidget(self.cellShape)
            self.seed = EcceSpinCtrl(self,
                                     name="ES.Runtype.LAMMPS.Seed",
                                     default=12345,
                                     hardRange="[1..)",
                                     softRange="[1..1000000]",
                                     label="Random seed for the velocities:",
                                     export=1)
            mdSizer.AddWidget(self.seed)
            self.panelSizer.Add(mdSizer)

        outSizer = EcceBoxSizer(self, label="Output", cols=1)
        self.thermoEvery = EcceSpinCtrl(self,
                                        name="ES.Runtype.LAMMPS.ThermoEvery",
                                        default=100,
                                        hardRange="[1..)",
                                        softRange="[1..100000]",
                                        label="Energies every (steps):",
                                        export=1)
        outSizer.AddWidget(self.thermoEvery)
        self.frameEvery = EcceSpinCtrl(self,
                                       name="ES.Runtype.LAMMPS.FrameEvery",
                                       default=100,
                                       hardRange="[1..)",
                                       softRange="[1..100000]",
                                       label="Trajectory frame every (steps):",
                                       export=1)
        outSizer.AddWidget(self.frameEvery)
        self.panelSizer.Add(outSizer)

        self.AddButtons()

    def CheckDependency(self):
        if EcceGlobals.Theory == "KremerGrest":
            return
        if EcceGlobals.RunType == "Geometry":
            relax = self.relaxCell.GetValue()
            self.minPressure.Enable(relax)
            self.cellShape.Enable(relax)
        elif EcceGlobals.RunType == "Molecular Dynamics":
            ensemble = self.ensemble.GetValue()
            self.tempDamp.Enable(ensemble != "NVE")
            self.pressure.Enable(ensemble == "NPT")
            self.pressDamp.Enable(ensemble == "NPT")
            self.cellShape.Enable(ensemble == "NPT")


frame = LammpsRunTypeFrame(None,
                           title="ECCE LAMMPS Editor: Runtype Details",
                           app=app,
                           helpURL="")
