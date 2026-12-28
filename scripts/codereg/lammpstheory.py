from templates import *

# LAMMPS "Theory Details": the interactions.  Every quantity is in the unit
# its label names; ai.lammps converts to the unit style chosen here.


def StoredBeforeCutoffs():
    """A calculation stored before the choice of cutoffs was there keeps its own."""
    if EcceGlobals.RestoreFlag != "GUIValues":
        return False
    try:
        with open(EcceGlobals.FdIn) as stored:
            have = {f[0] for f in (line.split("|") for line in stored) if len(f) > 1 and f[1].strip()}
    except IOError:
        return False
    return "ES.Theory.LAMMPS.PreparedSystem" in have and "ES.Theory.LAMMPS.PreparedCutoffs" not in have


SOURCES = ["a GROMACS run folder", "a box of molecules", "the structure shown, as a mineral (MINFF)"]


# Written by tools/packs/lammps_potentials.py from LAMMPS' folder of potentials.
METALS = {
    "EAM": [
        "choose one",
        "*_u3.eam: Ag Au Cu Ni Pd Pt (and their alloys, Foiles 1986)",
        "AlCu.eam.alloy: Al Cu (Cai 1996)",
        "AlFe_mm.eam.fs: Al Fe (Mendelev 2005)",
        "Al_jnp.eam: Al (Jacobsen 1987)",
        "Al_mm.eam.fs: Al (no paper named)",
        "Al_zhou.eam.alloy: Al (Zhou 2001)",
        "CoAl.eam.alloy: Co Al (Vailhe 1997)",
        "CuNi.eam.alloy: Ni Cu (Onat 2014)",
        "CuTa.eam.alloy: Cu Ta (Zhou 2004)",
        "CuZr_mm.eam.fs: Cu Zr (no paper named)",
        "Cu_mishin1.eam.alloy: Cu (Mishin 2001)",
        "Cu_smf7.eam: Cu (Foiles 1985)",
        "Cu_u6.eam: Cu (Adams 1989)",
        "Cu_zhou.eam.alloy: Cu (Zhou 2001)",
        "FeP_mm.eam.fs: Fe P (Ackland 2004)",
        "Fe_mm.eam.fs: Fe (Mendelev 2003)",
        "Mg_mm.eam.fs: Mg (Sun 2006)",
        "NiAlH_jea.eam.alloy: Ni Al H (Moody 1995)",
        "NiAlH_jea.eam.fs: Ni Al H (Moody 1995)",
        "Ni_smf7.eam: Ni (Foiles 1985)",
        "VFe_mm.eam.fs: V Fe (no paper named)",
        "W_zhou.eam.alloy: W (Zhou 2001)",
        "Zr_mm.eam.fs: Zr (Mendelev 2007)",
        "my own file",
    ],
    "MEAM": [
        "choose one",
        "AlSiMgCuFe.meam: Al Si Mg Cu Fe (Jelinek 2012)",
        "Bi.meam: Bi (Zhou 2021)",
        "Cu.meam: Cu (no paper named)",
        "MoCoNiVFeAlCr_2nn.meam: Mo Co Ni V Fe Al Cr (Wang 2023)",
        "Ni.meam: Ni (no paper named)",
        "SiC.meam: Si C (no paper named)",
        "WL.meam: W (Lee 2001)",
        "library.meam: Sn Cu Ag Au Ni Pd Pt Al Pb Rh Ir Li Na K V Nb Ta Cr Mo W Fe Si Mg C Bi (one element at a time, Baskes 1992)",
        "my own file",
    ],
    "Tersoff": [
        "choose one",
        "BNC.tersoff: N B C (Kinaci 2012)",
        "GaN.tersoff: Ga N (Nord 2003)",
        "Ge.tersoff: Ge (Mahdizadeh 2017)",
        "Si.tersoff: Si (Tersoff 1988)",
        "Si.tersoff.mod: Si (Kumagai 2007)",
        "Si.tersoff.modc: Si (no paper named)",
        "SiC.tersoff: C Si (Tersoff 1989)",
        "SiC.tersoff.zbl: Si C (Devanathan 1998)",
        "SiC_1989.tersoff: C Si (Tersoff 1989)",
        "SiC_1990.tersoff: C Si (Tersoff 1990)",
        "SiC_1994.tersoff: C Si (Tersoff 1994)",
        "SiC_Erhart-Albe.tersoff: C Si (Erhart 2005)",
        "SiO.tersoff: Si O (Mumetoh 2007)",
        "my own file",
    ],
    "StillingerWeber": [
        "choose one",
        "CdTe.sw: Cd Te (Wang 1989)",
        "CdTeZnSeHgS0.sw: Cd Te Zn Se Hg S (Zhou 2013)",
        "GaN.sw: Ga N (Bere 2006)",
        "Si.sw: Si (Stillinger 1985)",
        "my own file",
    ],
    "MachineLearned": [
        "choose one",
        "Cu_Zuo_JPCA2020.snapcoeff: Cu (Zuo 2020)",
        "Ge_Zuo_JPCA2020.snapcoeff: Ge (Zuo 2020)",
        "InP_JCPA2020.snapcoeff: In P (Cusentino 2020)",
        "Li_Zuo_JPCA2020.snapcoeff: Li (Zuo 2020)",
        "Mo_Chen_PRM2017.snapcoeff: Mo (Chen 2017)",
        "Mo_Zuo_JPCA2020.snapcoeff: Mo (Zuo 2020)",
        "Ni_Zuo_JPCA2020.snapcoeff: Ni (Zuo 2020)",
        "Si_Zuo_JPCA2020.snapcoeff: Si (Zuo 2020)",
        "Ta06A.snapcoeff: Ta (Thompson 2014)",
        "WBe_Wood_PRB2019.snapcoeff: W Be (Wood 2019)",
        "W_2940_2017_2.snapcoeff: W (Wood 2017)",
        "Cu-PBE-core-rep.ace: Cu (Lysogorskiy 2021)",
        "my own file",
    ],
}
TITLES = {
    "EAM": "Embedded Atom Potential (EAM)",
    "MEAM": "Modified Embedded Atom Potential (MEAM)",
    "Tersoff": "Tersoff Potential",
    "StillingerWeber": "Stillinger-Weber Potential",
    "MachineLearned": "Machine-Learned Potential (SNAP, ACE, MACE)",
}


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
                label="Element, epsilon (kcal/mol), sigma (Å), as in O 0.1554 3.1655; H 0 0"))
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
                label="As in O -0.82; H 0.41. No bonds: every pair of atoms interacts through these terms."))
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
                                      label="O-M-O angle constant (kJ/mol/rad²):",
                                      export=1)
            minSizer.AddWidget(self.angle)
            minSizer.AddWidget(wx.StaticText(self,
                label="Atom types and charges are assigned from the structure. No water yet."))
            self.panelSizer.Add(minSizer)

        if EcceGlobals.Theory == "Molecular":
            molSizer = EcceBoxSizer(self, label="Molecular Force Field, prepared as for GROMACS", cols=1)
            self.source = EcceComboBox(self, choices=SOURCES, name="ES.Theory.LAMMPS.SystemSource",
                                       default=0, label="System from:", export=1)
            molSizer.AddWidget(self.source)
            self.prepared = EcceTextInput(self,
                                          size=(260, -1),
                                          name="ES.Theory.LAMMPS.PreparedSystem",
                                          default="",
                                          label="Prepared system (folder):",
                                          export=1)
            molSizer.AddWidget(self.prepared)
            molSizer.AddWidget(wx.StaticText(self,
                label="A GROMACS Prepare, Optimize or Dynamics, or a folder with topol.top and conf.gro."))
            molSizer.AddWidget(wx.StaticText(self,
                label="Atoms, water, ions and force field come from there; the structure shown is not used."))
            # The same keys and defaults as lammpstheory.dlg; ai.lammps builds the system.
            self.boxWidgets = [
                EcceComboBox(self, choices=["oplsaa", "amber99sb-ildn", "charmm27", "gromos54a7"],
                             name="ES.Theory.LAMMPS.BoxForceField", default=0, label="Box: force field:", export=1),
                EcceComboBox(self, choices=["spce", "tip3p", "tip4p", "tip4pew", "spc"],
                             name="ES.Theory.LAMMPS.BoxWater", default=0, label="Box: water model:", export=1),
                EcceComboBox(self, choices=["water", "salt", "lj", "mol"],
                             name="ES.Theory.LAMMPS.BoxKind1", default=0, label="Box: first kind:", export=1),
                EcceSpinCtrl(self, hardRange="[1..)", softRange="[1..100000]", name="ES.Theory.LAMMPS.BoxN1",
                             default=500, label="Box: number of the first kind:", export=1),
                EcceComboBox(self, choices=["none", "water", "salt", "lj", "mol"],
                             name="ES.Theory.LAMMPS.BoxKind2", default=0, label="Box: second kind:", export=1),
                EcceSpinCtrl(self, hardRange="[1..)", softRange="[1..100000]", name="ES.Theory.LAMMPS.BoxN2",
                             default=10, label="Box: number of the second kind:", export=1),
                EcceFloatInput(self, unit="g/cm³", name="ES.Theory.LAMMPS.BoxDensity", default=1.0,
                               hardRange="(0..)", softRange="[0.1..3]", label="Box: density:", export=1),
                EcceTextInput(self, size=(260, -1), name="ES.Theory.LAMMPS.BoxAtom1", default="AR 0.3405 0.996 39.948",
                              label="Box: lj atom 1 (name, σ nm, ε kJ/mol, mass):", export=1),
                EcceTextInput(self, size=(260, -1), name="ES.Theory.LAMMPS.BoxAtom2", default="HE 0.2556 0.0845 4.0026",
                              label="Box: lj atom 2:", export=1),
                EcceTextInput(self, size=(260, -1), name="ES.Theory.LAMMPS.BoxMolecule1", default="",
                              label="Box: mol 1 (.itp; its .gro beside it):", export=1),
                EcceTextInput(self, size=(260, -1), name="ES.Theory.LAMMPS.BoxMolecule2", default="",
                              label="Box: mol 2 (.itp; its .gro beside it):", export=1)]
            for w in self.boxWidgets:
                molSizer.AddWidget(w)
            molSizer.AddWidget(wx.StaticText(self,
                label="Salt: that many Na+ and Cl- each. Packed here, as GROMACS Prepare packs a box; no GROMACS is needed."))
            self.mineralWidgets = [
                EcceComboBox(self, choices=["0", "250", "500", "1500"], name="ES.Theory.LAMMPS.MineralAngle", default=2,
                             label="Mineral: O-M-O angle constant (kJ/mol/rad²):", export=1),
                EcceComboBox(self, choices=["opc3", "opc", "spce", "tip3p", "tip4pew"], name="ES.Theory.LAMMPS.MineralWater",
                             default=0, label="Mineral: water model:", export=1),
                EcceComboBox(self, choices=["none", "to neutralise", "to neutralise, with salt"],
                             name="ES.Theory.LAMMPS.MineralIons", default=0, label="Mineral: add ions:", export=1),
                EcceFloatInput(self, unit="mol/L", name="ES.Theory.LAMMPS.MineralSalt", default=0.15,
                               hardRange="[0..)", softRange="[0..2]", label="Mineral: salt concentration:", export=1),
                EcceComboBox(self, choices=["Na", "Li", "K", "Rb", "Cs", "Mg", "Ca"],
                             name="ES.Theory.LAMMPS.MineralCation", default=0, label="Mineral: cation:", export=1),
                EcceComboBox(self, choices=["Cl", "F", "Br", "I"], name="ES.Theory.LAMMPS.MineralAnion",
                             default=0, label="Mineral: anion:", export=1),
                EcceFloatInput(self, unit="nm", name="ES.Theory.LAMMPS.MineralIonDistance", default=0.6,
                               hardRange="(0..)", softRange="[0.3..1.5]", label="Mineral: minimum ion distance:", export=1)]
            for w in self.mineralWidgets:
                molSizer.AddWidget(w)
            molSizer.AddWidget(wx.StaticText(self,
                label="Mineral: waters (O with two H) and Li, Na, K, Rb, Cs, F, Cl, Br, I atoms are kept as they are. Ions are added only as asked above: each replaces a water, as GROMACS genion does, with the total charge of the structure and the box volume counted here."))
            molSizer.AddWidget(wx.StaticText(self,
                label="Proteins: make the system with a GROMACS Prepare and name its folder."))
            molSizer.AddWidget(wx.StaticText(self,
                label="Martini beads bring their own cutoffs and electrostatics; the settings below are not used for them."))
            self.constraints = EcceComboBox(self,
                                            choices=["h-bonds", "none"],
                                            name="ES.Theory.LAMMPS.Constraints",
                                            default=0,
                                            label="Constrained bonds (water is always rigid):",
                                            export=1)
            molSizer.AddWidget(self.constraints)
            self.preparedCutoffs = EcceComboBox(self,
                                                choices=["as in the GROMACS run (.mdp)", "those given below"],
                                                name="ES.Theory.LAMMPS.PreparedCutoffs",
                                                default=1 if StoredBeforeCutoffs() else 0,
                                                label="Cutoffs:",
                                                export=1)
            molSizer.AddWidget(self.preparedCutoffs)
            molSizer.AddWidget(wx.StaticText(self,
                label="From the .mdp in the folder: cutoff, switch or shift, and correction. Without one, those below."))
            self.panelSizer.Add(molSizer)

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
                label="Reduced Lennard-Jones units: no kcal/mol, Å or K."))
            self.panelSizer.Add(meltSizer)
            self.AddButtons()
            return

        if EcceGlobals.Theory == "ReaxFF":
            reaxSizer = EcceBoxSizer(self, label="Reactive Force Field (ReaxFF)", cols=1)
            # The labels of parsers/lammps_potentials.json (tests/lammps/reaxff_test.py).
            self.potential = EcceComboBox(self,
                                     choices=["choose one",
                                              "ffield.reax.cho: C H O (C/H/O combustion)",
                                              "ffield.reax.AB: H O N B (ammonia borane)",
                                              "ffield.reax.AuO: H O Au (gold and water)",
                                              "ffield.reax.FC: C H O N S F Pt Cl Ni (fluorographene)",
                                              "ffield.reax.Fe_O_C_H: C H O Fe (iron oxides, water)",
                                              "ffield.reax.V_O_C_H: C H O V (vanadium oxide catalysts)",
                                              "ffield.reax.ZnOH: H O Zn (zinc oxide and water)",
                                              "ffield.reax.budzien: C H O N (PETN)",
                                              "ffield.reax.lg: C H O N (nitramines, with dispersion)",
                                              "ffield.reax.mattsson: C H O N S (hydrocarbon polymers)",
                                              "ffield.reax.rdx: C H O N (nitramines)",
                                              "my own file"],
                                          name="ES.Theory.LAMMPS.Potential",
                                          default=0,
                                          label="Force field:",
                                          export=1)
            reaxSizer.AddWidget(self.potential)
            self.potentialFile = EcceTextInput(self,
                                               size=(260, -1),
                                               name="ES.Theory.LAMMPS.PotentialFile",
                                               default="",
                                               label="My own file:",
                                               export=1)
            reaxSizer.AddWidget(self.potentialFile)
            reaxSizer.AddWidget(wx.StaticText(self,
                label="Bonds and charges follow from the distances at every step. Use a force field"))
            reaxSizer.AddWidget(wx.StaticText(self,
                label="only for the kind of chemistry it was made for, given in parentheses."))
            self.panelSizer.Add(reaxSizer)
            self.AddButtons()
            return

        if EcceGlobals.Theory in METALS:
            metalSizer = EcceBoxSizer(self, label=TITLES[EcceGlobals.Theory], cols=1)
            self.potential = EcceComboBox(self,
                                          choices=METALS[EcceGlobals.Theory],
                                          name="ES.Theory.LAMMPS.Potential",
                                          default=0,
                                          label="Potential:",
                                          export=1)
            metalSizer.AddWidget(self.potential)
            meam = EcceGlobals.Theory == "MEAM"
            self.potentialFile = EcceTextInput(self,
                                               size=(260, -1),
                                               name="ES.Theory.LAMMPS.PotentialFile",
                                               default="",
                                               label="My own library file:" if meam else "My own file:",
                                               export=1)
            metalSizer.AddWidget(self.potentialFile)
            if meam:
                self.meamFile = EcceTextInput(self,
                                              size=(260, -1),
                                              name="ES.Theory.LAMMPS.MeamParameterFile",
                                              default="",
                                              label="Its parameter file:",
                                              export=1)
                metalSizer.AddWidget(self.meamFile)
            if EcceGlobals.Theory == "MachineLearned":
                metalSizer.AddWidget(wx.StaticText(self,
                    label="SNAP: .snapcoeff, with .snapparam beside it. ACE: .yace. MACE: the .pt file converted"))
                metalSizer.AddWidget(wx.StaticText(self,
                    label="for LAMMPS, as a path on the machine that runs the calculation."))
                self.snapCore = EcceTextInput(self,
                                              size=(120, -1),
                                              name="ES.Theory.LAMMPS.SnapCore",
                                              default="",
                                              label="ZBL repulsion of my SNAP (Å), or empty:",
                                              export=1)
                metalSizer.AddWidget(self.snapCore)
                metalSizer.AddWidget(wx.StaticText(self,
                    label="Not every LAMMPS has these: see the help page. Use a potential only for what it was fitted to."))
                self.panelSizer.Add(metalSizer)
                self.AddButtons()
                return
            metalSizer.AddWidget(wx.StaticText(self,
                label="The potential must have every element of the structure; without a choice the"))
            metalSizer.AddWidget(wx.StaticText(self,
                label="input tells which ones do. Use it only for the phases its paper tested."))
            self.panelSizer.Add(metalSizer)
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

        if EcceGlobals.Theory != "Molecular":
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
        if EcceGlobals.Theory == "Molecular":
            source = self.source.GetValue()
            self.prepared.Enable(source == SOURCES[0])
            for w in self.boxWidgets:
                w.Enable(source == SOURCES[1])
            for w in self.mineralWidgets:
                w.Enable(source == SOURCES[2])
        if EcceGlobals.Theory == "ReaxFF" or EcceGlobals.Theory in METALS:
            own = self.potential.GetValue() == "my own file"
            self.potentialFile.Enable(own)
            if EcceGlobals.Theory == "MEAM":
                self.meamFile.Enable(own)
            if EcceGlobals.Theory == "MachineLearned":
                self.snapCore.Enable(own)


frame = LammpsTheoryFrame(None,
                          title="ECCE LAMMPS Editor: Theory Details",
                          app=app,
                          helpURL="")
