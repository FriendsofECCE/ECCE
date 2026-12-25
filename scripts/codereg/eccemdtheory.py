from templates import *

# ECCE-MD "Theory Details".  ai.eccemd converts the units of the labels to those of
# ecce-md (nm, ps).


class EcceMdTheoryFrame(EcceFrame):
    def __init__(self, parent, title, app, helpURL=""):
        EcceFrame.__init__(self, parent, title)
        panel = EcceMdTheoryPanel(self, helpURL)
        self.Finalize()


class EcceMdTheoryPanel(EccePanel):
    def __init__(self, parent, helpURL):
        EccePanel.__init__(self, parent, helpURL)

        if EcceGlobals.Theory == "KremerGrest":
            box = EcceBoxSizer(self, label="Polymer of Beads (Kremer-Grest)", cols=1)
            self.chains = EcceSpinCtrl(self,
                                       name="ES.Theory.ECCEMD.Chains",
                                       default=50,
                                       hardRange="[1..)",
                                       softRange="[10..1000]",
                                       label="Chains:",
                                       export=1)
            box.AddWidget(self.chains)
            self.chainLength = EcceSpinCtrl(self,
                                            name="ES.Theory.ECCEMD.ChainLength",
                                            default=20,
                                            hardRange="[2..)",
                                            softRange="[5..200]",
                                            label="Beads per chain:",
                                            export=1)
            box.AddWidget(self.chainLength)
            self.beadDensity = EcceFloatInput(self,
                                              name="ES.Theory.ECCEMD.BeadDensity",
                                              default=0.85,
                                              hardRange="(0..)",
                                              softRange="[0.3..1]",
                                              label="Bead density (reduced):",
                                              export=1)
            box.AddWidget(self.beadDensity)
            box.AddWidget(wx.StaticText(self, label="The beads are made from these numbers; the structure in the Builder is not used."))
            self.panelSizer.Add(box)
            self.AddButtons()
            return
        if EcceGlobals.Theory == "CookeLipid":
            box = EcceBoxSizer(self, label="Lipids of Three Beads (Cooke, Kremer and Deserno)", cols=1)
            self.lipids = EcceSpinCtrl(self,
                                       name="ES.Theory.ECCEMD.Lipids",
                                       default=164,
                                       hardRange="[2..)",
                                       softRange="[50..1000]",
                                       label="Lipids:",
                                       export=1)
            box.AddWidget(self.lipids)
            self.edge = EcceFloatInput(self,
                                       name="ES.Theory.ECCEMD.LipidBoxEdge",
                                       default=10.0,
                                       hardRange="[4..)",
                                       softRange="[6..30]",
                                       label="Box edge along x and y (sigma):",
                                       export=1)
            box.AddWidget(self.edge)
            self.height = EcceFloatInput(self,
                                         name="ES.Theory.ECCEMD.LipidBoxHeight",
                                         default=16.0,
                                         hardRange="[4..)",
                                         softRange="[10..40]",
                                         label="Box height (sigma):",
                                         export=1)
            box.AddWidget(self.height)
            self.lipidStart = EcceComboBox(self,
                                           choices=["random places", "ready bilayer"],
                                           name="ES.Theory.ECCEMD.LipidStart",
                                           default=0,
                                           label="Start:",
                                           export=1)
            box.AddWidget(self.lipidStart)
            box.AddWidget(wx.StaticText(self, label="The beads are made from these numbers; the structure in the Builder is not used."))
            self.panelSizer.Add(box)
            self.AddButtons()
            return

        box1 = EcceBoxSizer(self, label="Water", cols=1)
        self.waterModel = EcceComboBox(self,
                                       choices=["SPC/E (rigid)", "TIP3P (rigid)", "SPC/Fw (flexible)"],
                                       name="ES.Theory.ECCEMD.WaterModel",
                                       default=0,
                                       label="Water model:",
                                       export=1)
        box1.AddWidget(self.waterModel)
        box1.AddWidget(wx.StaticText(self, label="Used for water, and for Na+ and Cl- (rigid models only)."))
        box1.AddWidget(wx.StaticText(self, label="Other parameters follow from the molecules of the structure."))
        self.panelSizer.Add(box1)

        box2 = EcceBoxSizer(self, label="Range", cols=1)
        self.cutoff = EcceFloatInput(self,
                                     unit="A",
                                     name="ES.Theory.ECCEMD.Cutoff",
                                     default=9.0,
                                     hardRange="(0..)",
                                     softRange="[6..14]",
                                     label="Cutoff:",
                                     export=1)
        box2.AddWidget(self.cutoff)
        self.tailCorrection = EcceCheckBox(self,
                                           name="ES.Theory.ECCEMD.TailCorrection",
                                           default=True,
                                           label=" Lennard-Jones correction beyond the cutoff (not in NVE)",
                                           export=1)
        box2.AddWidget(self.tailCorrection)
        self.panelSizer.Add(box2)

        box3 = EcceBoxSizer(self, label="Filling a Box (structure without a cell)", cols=1)
        self.copies = EcceSpinCtrl(self,
                                   name="ES.Theory.ECCEMD.Copies",
                                   default=500,
                                   hardRange="[1..)",
                                   softRange="[10..5000]",
                                   label="Copies of the structure:",
                                   export=1)
        box3.AddWidget(self.copies)
        self.density = EcceFloatInput(self,
                                      unit="g/cm3",
                                      name="ES.Theory.ECCEMD.Density",
                                      default=1.0,
                                      hardRange="(0..)",
                                      softRange="[0.001..5]",
                                      label="Density:",
                                      export=1)
        box3.AddWidget(self.density)
        box3.AddWidget(wx.StaticText(self, label="A structure with a cell is used as it is; these two are then ignored."))
        self.panelSizer.Add(box3)

        self.AddButtons()

    def CheckDependency(self):
        pass


frame = EcceMdTheoryFrame(None,
                          title="ECCE-MD Editor: Theory Details",
                          app=app,
                          helpURL="")
