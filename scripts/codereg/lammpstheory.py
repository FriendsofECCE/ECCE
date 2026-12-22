from templates import *

# LAMMPS "Theory Details": the interactions.  Every quantity is in the unit
# its label names; ai.lammps converts to the unit style chosen here.


class LammpsTheoryFrame(EcceFrame):
    def __init__(self, parent, title, app, helpURL=""):
        EcceFrame.__init__(self, parent, title)
        panel = LammpsTheoryPanel(self, helpURL)
        self.Finalize()


class LammpsTheoryPanel(EccePanel):
    def __init__(self, parent, helpURL):
        EccePanel.__init__(self, parent, helpURL)

        ljSizer = EcceBoxSizer(self, label="Lennard-Jones", cols=1)
        # A missing element is an error in ai.lammps, never a default.
        self.lj = EcceTextInput(self,
                                size=(260, -1),
                                name="ES.Theory.LAMMPS.LJParameters",
                                default="",
                                label="Parameters:",
                                tip="Element, epsilon (kcal/mol) and sigma (Angstrom), "
                                    "separated by semicolons: Ar 0.238 3.405; Kr 0.318 3.65",
                                export=1)
        ljSizer.AddWidget(self.lj)
        ljSizer.AddWidget(wx.StaticText(self,
            label="Element, epsilon (kcal/mol), sigma (A); next element"))
        self.mixing = EcceComboBox(self,
                                   choices=["arithmetic", "geometric"],
                                   name="ES.Theory.LAMMPS.Mixing",
                                   default=0,
                                   label="Mixing of sigma:",
                                   export=1)
        ljSizer.AddWidget(self.mixing)
        self.cutoff = EcceFloatInput(self,
                                     unit="A",
                                     name="ES.Theory.LAMMPS.Cutoff",
                                     default=10.0,
                                     hardRange="(0..)",
                                     softRange="[6..20]",
                                     label="Cutoff:",
                                     export=1)
        ljSizer.AddWidget(self.cutoff)
        self.tail = EcceCheckBox(self,
                                 label=" Long-range correction to energy and pressure (periodic cell)",
                                 name="ES.Theory.LAMMPS.TailCorrection",
                                 default=True,
                                 export=1)
        ljSizer.AddWidget(self.tail)
        self.panelSizer.Add(ljSizer)

        unitSizer = EcceBoxSizer(self, label="LAMMPS Input", cols=1)
        self.units = EcceComboBox(self,
                                  choices=["real", "metal"],
                                  name="ES.Theory.LAMMPS.Units",
                                  default=0,
                                  label="Unit style:",
                                  export=1)
        unitSizer.AddWidget(self.units)
        unitSizer.AddWidget(wx.StaticText(self,
            label="real: kcal/mol, fs, atm; metal: eV, ps, bar. "
                  "The values above are converted."))
        self.panelSizer.Add(unitSizer)

        self.AddButtons()

    def CheckDependency(self):
        pass


frame = LammpsTheoryFrame(None,
                          title="ECCE LAMMPS Editor: Theory Details",
                          app=app,
                          helpURL="")
