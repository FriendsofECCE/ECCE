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
            elasticSizer = EcceBoxSizer(self, label="Elastic constants after the minimisation", cols=1)
            self.elastic = EcceCheckBox(self,
                                        name="ES.Runtype.LAMMPS.Elastic",
                                        default=False,
                                        label=" Elastic constants of the crystal",
                                        export=1)
            elasticSizer.AddWidget(self.elastic)
            self.elasticStrain = EcceFloatInput(self,
                                                unit="%",
                                                name="ES.Runtype.LAMMPS.ElasticStrain",
                                                default=0.1,
                                                hardRange="(0..5]",
                                                label="Strain, both ways:",
                                                export=1)
            elasticSizer.AddWidget(self.elasticStrain)
            self.elasticNote = wx.StaticText(self, label="The relaxed cell is strained in six ways, both ways each, and minimised again.\n"
                                 "For a periodic crystal; relax the cell as well.")
            elasticSizer.AddWidget(self.elasticNote)
            self.panelSizer.Add(elasticSizer)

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
            stageSizer = EcceBoxSizer(self, label="Stages before production", cols=1)
            self.stageMinimise = EcceCheckBox(self,
                                              name="ES.Runtype.LAMMPS.StageMinimise",
                                              default=False,
                                              label=" Minimisation",
                                              export=1)
            stageSizer.AddWidget(self.stageMinimise)
            self.maxSteps = EcceSpinCtrl(self,
                                         name="ES.Runtype.LAMMPS.MaxSteps",
                                         default=5000,
                                         hardRange="[1..)",
                                         softRange="[1..100000]",
                                         label="Maximum steps:",
                                         export=1)
            stageSizer.AddWidget(self.maxSteps)
            self.stageHeating = EcceCheckBox(self,
                                             name="ES.Runtype.LAMMPS.StageHeating",
                                             default=False,
                                             label=" Heating (NVT, to the temperature below)",
                                             export=1)
            stageSizer.AddWidget(self.stageHeating)
            self.heatingFrom = EcceFloatInput(self,
                                              name="ES.Runtype.LAMMPS.HeatingFrom",
                                              unit="K",
                                              default=10.0,
                                              hardRange="(0..)",
                                              softRange="[1..3000]",
                                              label="From the temperature:",
                                              export=1)
            stageSizer.AddWidget(self.heatingFrom)
            self.heatingSteps = EcceSpinCtrl(self,
                                             name="ES.Runtype.LAMMPS.HeatingSteps",
                                             default=10000,
                                             hardRange="[1..)",
                                             softRange="[100..10000000]",
                                             label="Heating steps:",
                                             export=1)
            stageSizer.AddWidget(self.heatingSteps)
            self.stageEquilibrate = EcceCheckBox(self,
                                                 name="ES.Runtype.LAMMPS.StageEquilibrate",
                                                 default=False,
                                                 label=" Equilibration",
                                                 export=1)
            stageSizer.AddWidget(self.stageEquilibrate)
            self.equilibrationEnsemble = EcceComboBox(self,
                                                      name="ES.Runtype.LAMMPS.EquilibrationEnsemble",
                                                      choices=["NVT", "NPT"],
                                                      default=0,
                                                      label="Equilibration ensemble:",
                                                      export=1)
            stageSizer.AddWidget(self.equilibrationEnsemble)
            self.equilibrationSteps = EcceSpinCtrl(self,
                                                   name="ES.Runtype.LAMMPS.EquilibrationSteps",
                                                   default=10000,
                                                   hardRange="[1..)",
                                                   softRange="[100..10000000]",
                                                   label="Equilibration steps:",
                                                   export=1)
            stageSizer.AddWidget(self.equilibrationSteps)
            self.panelSizer.Add(stageSizer)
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
            if EcceGlobals.Theory == "Molecular":
                # Keys of their own: 1 fs or isotropic pressure would make a poor run of a bilayer of beads.
                martiniSizer = EcceBoxSizer(self, label="If the prepared system is of Martini beads, used instead", cols=1)
                self.beadStep = EcceFloatInput(self,
                                               unit="fs",
                                               name="ES.Runtype.LAMMPS.BeadTimeStep",
                                               default=20.0,
                                               hardRange="(0..)",
                                               softRange="[1..30]",
                                               label="Time step:",
                                               export=1)
                martiniSizer.AddWidget(self.beadStep)
                self.beadTempDamp = EcceFloatInput(self,
                                                   unit="fs",
                                                   name="ES.Runtype.LAMMPS.BeadTempDamp",
                                                   default=1000.0,
                                                   hardRange="(0..)",
                                                   softRange="[100..10000]",
                                                   label="Thermostat time:",
                                                   export=1)
                martiniSizer.AddWidget(self.beadTempDamp)
                self.beadPressDamp = EcceFloatInput(self,
                                                    unit="fs",
                                                    name="ES.Runtype.LAMMPS.BeadPressDamp",
                                                    default=4000.0,
                                                    hardRange="(0..)",
                                                    softRange="[1000..100000]",
                                                    label="Barostat time:",
                                                    export=1)
                martiniSizer.AddWidget(self.beadPressDamp)
                self.beadShape = EcceComboBox(self,
                                              choices=["semi-isotropic", "isotropic", "anisotropic"],
                                              name="ES.Runtype.LAMMPS.BeadCellShape",
                                              default=0,
                                              label="Cell changes:",
                                              export=1)
                martiniSizer.AddWidget(self.beadShape)
                self.panelSizer.Add(martiniSizer)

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

        # The rest is for few runs: one row each until it is switched on.
        if EcceGlobals.RunType == "Molecular Dynamics" and EcceGlobals.Theory != "KremerGrest":
            rampSizer = EcceBoxSizer(self, label="Change the temperature or the pressure during production", cols=1)
            self.ramp = EcceCheckBox(self,
                                     name="ES.Runtype.LAMMPS.TemperatureRamp",
                                     default=False,
                                     label=" Change the temperature during production",
                                     export=1)
            rampSizer.AddWidget(self.ramp)
            self.finalTemperature = EcceFloatInput(self,
                                                   name="ES.Runtype.LAMMPS.FinalTemperature",
                                                   unit="K",
                                                   default=300.0,
                                                   hardRange="(0..)",
                                                   softRange="[1..3000]",
                                                   label="Temperature at the end:",
                                                   export=1)
            rampSizer.AddWidget(self.finalTemperature)
            self.pressureRamp = EcceCheckBox(self,
                                             name="ES.Runtype.LAMMPS.PressureRamp",
                                             default=False,
                                             label=" Change the pressure during production",
                                             export=1)
            rampSizer.AddWidget(self.pressureRamp)
            self.finalPressure = EcceFloatInput(self,
                                                name="ES.Runtype.LAMMPS.FinalPressure",
                                                unit="bar",
                                                default=1.0,
                                                label="Pressure at the end:",
                                                export=1)
            rampSizer.AddWidget(self.finalPressure)
            self.holdSteps = EcceSpinCtrl(self,
                                          name="ES.Runtype.LAMMPS.HoldSteps",
                                          default=0,
                                          hardRange="[0..)",
                                          softRange="[0..10000000]",
                                          label="Steps to hold after the change (0: none):",
                                          export=1)
            rampSizer.AddWidget(self.holdSteps)
            self.panelSizer.Add(rampSizer)
            restrainSizer = EcceBoxSizer(self, label="Position restraints", cols=1)
            self.restrain = EcceCheckBox(self,
                                         name="ES.Runtype.LAMMPS.Restrain",
                                         default=False,
                                         label=" Hold atoms near their start with springs",
                                         export=1)
            restrainSizer.AddWidget(self.restrain)
            self.noStageNote = wx.StaticText(self, label="No stage above is switched on, so there is nothing to hold the atoms in:\n"
                                 "switch one on, or choose never.")
            restrainSizer.AddWidget(self.noStageNote)
            self.fourStepsNote = wx.StaticText(self, label="The four steps are parts of the equilibration: switch it on above.")
            restrainSizer.AddWidget(self.fourStepsNote)
            # Water and ions are known only in a system prepared as for GROMACS.
            atoms = ["atoms by number"]
            if EcceGlobals.Theory == "Molecular":
                atoms.append("all heavy atoms but water and ions")
            self.restrainAtoms = EcceComboBox(self,
                                              name="ES.Runtype.LAMMPS.RestrainAtoms",
                                              choices=atoms,
                                              default=len(atoms) - 1,
                                              label="Atoms:",
                                              export=1)
            restrainSizer.AddWidget(self.restrainAtoms)
            self.restrainNumbers = EcceTextInput(self,
                                                 name="ES.Runtype.LAMMPS.RestrainNumbers",
                                                 default="",
                                                 label="Atom numbers (as in 1-20, 45):",
                                                 export=1)
            restrainSizer.AddWidget(self.restrainNumbers)
            self.restrainForce = EcceFloatInput(self,
                                                name="ES.Runtype.LAMMPS.RestrainForce",
                                                unit="kJ/mol/nm^2",
                                                default=1000.0,
                                                hardRange="(0..)",
                                                softRange="[10..100000]",
                                                label="Force constant:",
                                                export=1)
            restrainSizer.AddWidget(self.restrainForce)
            self.restrainRelease = EcceComboBox(self,
                                                name="ES.Runtype.LAMMPS.RestrainRelease",
                                                choices=["after equilibration", "in four steps", "never"],
                                                default=0,
                                                label="Released (in four steps: during equilibration):",
                                                export=1)
            restrainSizer.AddWidget(self.restrainRelease)
            self.panelSizer.Add(restrainSizer)
            stretchSizer = EcceBoxSizer(self, label="Stretch or shear the cell during production", cols=1)
            self.stretch = EcceCheckBox(self,
                                        name="ES.Runtype.LAMMPS.Stretch",
                                        default=False,
                                        label=" Stretch, compress or shear the cell",
                                        export=1)
            stretchSizer.AddWidget(self.stretch)
            self.stretchAxis = EcceComboBox(self,
                                            name="ES.Runtype.LAMMPS.StretchAxis",
                                            choices=["x", "y", "z", "xy", "xz", "yz"],
                                            default=0,
                                            label="Along (xy: shear, y slides along x):",
                                            export=1)
            stretchSizer.AddWidget(self.stretchAxis)
            self.stretchBy = EcceComboBox(self,
                                          name="ES.Runtype.LAMMPS.StretchBy",
                                          choices=["final strain", "rate"],
                                          default=0,
                                          label="Set by:",
                                          export=1)
            stretchSizer.AddWidget(self.stretchBy)
            self.stretchStrain = EcceFloatInput(self,
                                                name="ES.Runtype.LAMMPS.StretchStrain",
                                                unit="%",
                                                default=3.0,
                                                label="Final strain (negative: compression):",
                                                export=1)
            stretchSizer.AddWidget(self.stretchStrain)
            self.stretchRate = EcceExpInput(self,
                                            name="ES.Runtype.LAMMPS.StretchRate",
                                            unit="1/ps",
                                            default=0.001,
                                            label="Rate, fraction of the length:",
                                            export=1)
            stretchSizer.AddWidget(self.stretchRate)
            self.stretchSides = EcceComboBox(self,
                                             name="ES.Runtype.LAMMPS.StretchSides",
                                             choices=["free", "fixed"],
                                             default=0,
                                             label="Other directions (free: zero pressure):",
                                             export=1)
            stretchSizer.AddWidget(self.stretchSides)
            self.stretchNote = wx.StaticText(self, label="The shape changes evenly over the whole production. Not together with\n"
                                 "restraints, elastic constants or thermal conductivity.")
            stretchSizer.AddWidget(self.stretchNote)
            self.panelSizer.Add(stretchSizer)
            elasticSizer = EcceBoxSizer(self, label="Elastic constants during production", cols=1)
            self.elastic = EcceCheckBox(self,
                                        name="ES.Runtype.LAMMPS.Elastic",
                                        default=False,
                                        label=" Elastic constants of the crystal",
                                        export=1)
            elasticSizer.AddWidget(self.elastic)
            self.elasticStrain = EcceFloatInput(self,
                                                unit="%",
                                                name="ES.Runtype.LAMMPS.ElasticStrainHot",
                                                default=1.0,
                                                hardRange="(0..5]",
                                                label="Strain, both ways:",
                                                export=1)
            elasticSizer.AddWidget(self.elasticStrain)
            self.elasticNote = wx.StaticText(self, label="For a periodic crystal in NVT at one temperature. The production is shared by\n"
                                 "13 cells of different strain, and each needs 13 energy lines or more: with energies\n"
                                 "every 100 steps at least 16900 steps.")
            elasticSizer.AddWidget(self.elasticNote)
            self.panelSizer.Add(elasticSizer)
            heatSizer = EcceBoxSizer(self, label="Thermal conductivity during production", cols=1)
            # LAMMPS has no correct heat flux for many-body potentials and charged minerals.
            ways = ["no", "gradient"]
            if EcceGlobals.Theory in ("LJ", "EAM", "Molecular"):
                ways.append("fluctuations")
            self.heat = EcceComboBox(self,
                                     choices=ways,
                                     name="ES.Runtype.LAMMPS.Heat",
                                     default=0,
                                     label="Thermal conductivity from:",
                                     export=1)
            heatSizer.AddWidget(self.heat)
            self.heatFluxEvery = EcceSpinCtrl(self,
                                              hardRange="[1..)",
                                              name="ES.Runtype.LAMMPS.HeatFluxEvery",
                                              default=5,
                                              label="Steps between heat fluxes:",
                                              export=1)
            heatSizer.AddWidget(self.heatFluxEvery)
            self.heatExchangeEvery = EcceSpinCtrl(self,
                                                  hardRange="[1..)",
                                                  name="ES.Runtype.LAMMPS.HeatExchangeEvery",
                                                  default=100,
                                                  label="Steps between exchanges:",
                                                  export=1)
            heatSizer.AddWidget(self.heatExchangeEvery)
            self.fluxNote = wx.StaticText(self, label="From the heat flux at equilibrium (Green-Kubo), in NVE or NVT. For atoms and\n"
                                 "molecules without long-range charges. A good value needs 100 000 heat fluxes\n"
                                 "or more.")
            heatSizer.AddWidget(self.fluxNote)
            self.gradientNote = wx.StaticText(self, label="Heat is carried from one layer to another (Müller-Plathe) and the temperature\n"
                                 "between them is measured, in NVE or NVT. For cells with right angles, without\n"
                                 "constrained bonds.")
            heatSizer.AddWidget(self.gradientNote)
            self.panelSizer.Add(heatSizer)
            restartSizer = EcceBoxSizer(self, label="Restart", cols=1)
            self.writeRestart = EcceCheckBox(self,
                                             name="ES.Runtype.LAMMPS.WriteRestart",
                                             default=False,
                                             label=" Write restart files",
                                             export=1)
            restartSizer.AddWidget(self.writeRestart)
            self.restartEvery = EcceSpinCtrl(self,
                                             name="ES.Runtype.LAMMPS.RestartEvery",
                                             default=10000,
                                             hardRange="[1..)",
                                             softRange="[100..10000000]",
                                             label="Restart file every (steps):",
                                             export=1)
            restartSizer.AddWidget(self.restartEvery)
            self.continueFrom = EcceTextInput(self,
                                              name="ES.Runtype.LAMMPS.ContinueFrom",
                                              default="",
                                              label="Continue from (folder or file on the compute machine):",
                                              export=1)
            restartSizer.AddWidget(self.continueFrom)
            self.panelSizer.Add(restartSizer)

        if EcceGlobals.Theory != "KremerGrest":
            ownSizer = EcceBoxSizer(self, label="Own input lines", cols=1)
            self.ownLines = EcceTextInput(self,
                                          name="ES.Runtype.LAMMPS.OwnLines",
                                          default="",
                                          label="LAMMPS commands, with ; between them:",
                                          export=1)
            ownSizer.AddWidget(self.ownLines)
            self.panelSizer.Add(ownSizer)

        self.AddButtons()

    def ShowWhen(self, on, *widgets):
        for widget in widgets:
            self.panelSizer.Show(widget, on, recursive=True)

    def CheckDependency(self):
        """Greys and folds the rows in the order of lammpsruntype.dlg: each
        change of state is sent."""
        if EcceGlobals.Theory == "KremerGrest":
            return
        if EcceGlobals.RunType == "Geometry":
            relax, elastic = self.relaxCell.GetValue(), self.elastic.GetValue()
            self.minPressure.Enable(relax)
            self.cellShape.Enable(relax)
            self.elasticStrain.Enable(elastic)
            self.ShowWhen(elastic, self.elasticStrain, self.elasticNote)
        elif EcceGlobals.RunType == "Molecular Dynamics":
            ensemble = self.ensemble.GetValue()
            minimise, heating, settling = (w.GetValue() for w in (self.stageMinimise, self.stageHeating, self.stageEquilibrate))
            pressure = ensemble == "NPT" or (settling and self.equilibrationEnsemble.GetValue() == "NPT")
            stretch, by_rate = self.stretch.GetValue(), self.stretchBy.GetValue() == "rate"

            def rows(on, *widgets):
                for widget in widgets:
                    widget.Enable(on)
                self.ShowWhen(on, *widgets)

            rows(minimise, self.maxSteps)
            rows(heating, self.heatingFrom, self.heatingSteps)
            rows(settling, self.equilibrationEnsemble, self.equilibrationSteps)
            self.tempDamp.Enable(ensemble != "NVE" or heating or settling)
            self.pressure.Enable(pressure)
            self.pressDamp.Enable(pressure or (stretch and self.stretchSides.GetValue() == "free"))
            self.cellShape.Enable(pressure)
            self.ramp.Enable(ensemble != "NVE")
            warmer = ensemble != "NVE" and self.ramp.GetValue()
            rows(warmer, self.finalTemperature)
            self.pressureRamp.Enable(ensemble == "NPT")
            denser = ensemble == "NPT" and self.pressureRamp.GetValue()
            rows(denser, self.finalPressure)
            rows(warmer or denser, self.holdSteps)
            restrain, release = self.restrain.GetValue(), self.restrainRelease.GetValue()
            self.ShowWhen(restrain and release != "never" and not (minimise or heating or settling), self.noStageNote)
            self.ShowWhen(restrain and release == "in four steps" and not settling and (minimise or heating), self.fourStepsNote)
            rows(restrain, self.restrainAtoms)
            rows(restrain and self.restrainAtoms.GetValue() == "atoms by number", self.restrainNumbers)
            rows(restrain, self.restrainForce, self.restrainRelease)
            rows(stretch, self.stretchAxis, self.stretchBy)
            rows(stretch and not by_rate, self.stretchStrain)
            rows(stretch and by_rate, self.stretchRate)
            rows(stretch, self.stretchSides)
            self.ShowWhen(stretch, self.stretchNote)
            rows(self.elastic.GetValue(), self.elasticStrain)
            self.ShowWhen(self.elastic.GetValue(), self.elasticNote)
            fluctuations, gradient = self.heat.GetValue() == "fluctuations", self.heat.GetValue() == "gradient"
            rows(fluctuations, self.heatFluxEvery)
            rows(gradient, self.heatExchangeEvery)
            self.ShowWhen(fluctuations, self.fluxNote)
            self.ShowWhen(gradient, self.gradientNote)
            self.ShowWhen(self.writeRestart.GetValue(), self.restartEvery)
        self.Layout()


frame = LammpsRunTypeFrame(None,
                           title="ECCE LAMMPS Editor: Runtype Details",
                           app=app,
                           helpURL="")
