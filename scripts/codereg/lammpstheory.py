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

        if EcceGlobals.Theory == "LJ":
            ljSizer = EcceBoxSizer(self, label="Lennard-Jones and Charges", cols=1)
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
            self.charges = EcceTextInput(self,
                                         size=(260, -1),
                                         name="ES.Theory.LAMMPS.Charges",
                                         default="",
                                         label="Charges (e), or none:",
                                         tip="Element and charge, separated by semicolons: Na 1; Cl -1. "
                                             "Type none if the atoms are neutral.",
                                         export=1)
            ljSizer.AddWidget(self.charges)
            ljSizer.AddWidget(wx.StaticText(self,
                label="No bonds: every pair of atoms interacts through these terms."))
            self.panelSizer.Add(ljSizer)

        if EcceGlobals.Theory == "ClayFF":
            claySizer = EcceBoxSizer(self, label="ClayFF", cols=1)
            self.bend = EcceComboBox(self,
                                     choices=["none", "Pouvreau 2017 (Al, Mg)",
                                              "Cygan 2004 (all metals)"],
                                     name="ES.Theory.LAMMPS.ClayffBend",
                                     default=0,
                                     label="Metal-O-H bend:",
                                     export=1)
            claySizer.AddWidget(self.bend)
            claySizer.AddWidget(wx.StaticText(self,
                label="Atom types and charges are assigned from the structure. "
                      "Water is flexible SPC."))
            self.panelSizer.Add(claySizer)

        if EcceGlobals.Theory == "MINFF":
            minSizer = EcceBoxSizer(self, label="MINFF", cols=1)
            self.angle = EcceComboBox(self,
                                      choices=["0", "250", "500", "1500"],
                                      name="ES.Theory.LAMMPS.MinffAngle",
                                      default=2,
                                      label="O-M-O angle constant (kJ/mol/rad^2):",
                                      export=1)
            minSizer.AddWidget(self.angle)
            minSizer.AddWidget(wx.StaticText(self,
                label="Atom types and charges are assigned from the structure. No water yet."))
            self.panelSizer.Add(minSizer)

        if EcceGlobals.Theory == "KremerGrest":
            meltSizer = EcceBoxSizer(self, label="Bead-Spring Melt (Kremer-Grest)", cols=1)
            self.chains = EcceSpinCtrl(self,
                                       hardRange="[1..)",
                                       softRange="[10..5000]",
                                       name="ES.Theory.LAMMPS.Chains",
                                       default=50,
                                       label="Chains:",
                                       export=1)
            meltSizer.AddWidget(self.chains)
            self.length = EcceSpinCtrl(self,
                                       hardRange="[2..)",
                                       softRange="[5..1000]",
                                       name="ES.Theory.LAMMPS.ChainLength",
                                       default=20,
                                       label="Beads per chain:",
                                       export=1)
            meltSizer.AddWidget(self.length)
            self.density = EcceFloatInput(self,
                                          name="ES.Theory.LAMMPS.BeadDensity",
                                          default=0.85,
                                          hardRange="(0..)",
                                          softRange="[0.3..1]",
                                          label="Bead density (reduced):",
                                          export=1)
            meltSizer.AddWidget(self.density)
            meltSizer.AddWidget(wx.StaticText(self,
                label="The beads are made from these numbers; the structure in the Builder is not used."))
            meltSizer.AddWidget(wx.StaticText(self,
                label="Reduced Lennard-Jones units: no kcal/mol, Angstrom or K."))
            self.panelSizer.Add(meltSizer)
            self.AddButtons()
            return

        cutSizer = EcceBoxSizer(self, label="Range", cols=1)
        self.cutoff = EcceFloatInput(self,
                                     unit="A",
                                     name="ES.Theory.LAMMPS.Cutoff",
                                     default=10.0,
                                     hardRange="(0..)",
                                     softRange="[6..20]",
                                     label="Cutoff:",
                                     export=1)
        cutSizer.AddWidget(self.cutoff)
        self.tail = EcceCheckBox(self,
                                 label=" Lennard-Jones correction beyond the cutoff (periodic cell)",
                                 name="ES.Theory.LAMMPS.TailCorrection",
                                 default=True,
                                 export=1)
        cutSizer.AddWidget(self.tail)
        self.kspace = EcceExpInput(self,
                                   name="ES.Theory.LAMMPS.KspaceAccuracy",
                                   default=1e-05,
                                   hardRange="(0..)",
                                   label="Accuracy of long-range electrostatics (periodic cell):",
                                   export=1)
        cutSizer.AddWidget(self.kspace)
        self.panelSizer.Add(cutSizer)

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
