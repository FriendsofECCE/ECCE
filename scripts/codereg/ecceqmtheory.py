from templates import *

# ECCE-QM "Theory Details" dialog.  Deliberately almost empty: the engine is
# for students, so there are no threshold, grid, memory or thread settings.
# The DFT functional list is the one place to add a functional (the keyword
# it maps to is in ai.ecceqm's %XCKeyword).

XC_FUNCTIONALS = ["SVWN", "PBE", "r2SCAN", "TPSS", "B3LYP", "PBE0", "TPSSh", "CAM-B3LYP", "wB97X", "LC-wPBE"]
# Long-range exchange: the engine refuses density fitting and D3(BJ).
RANGE_SEPARATED = ("CAM-B3LYP", "wB97X", "LC-wPBE")
# Kinetic-energy-density functionals: the engine has no response kernel for them.
META_GGA = ("r2SCAN", "TPSS", "TPSSh")
XC_DEFAULT = "B3LYP"
META_NOTE = ("Meta-GGA: uses the kinetic-energy density. Frequencies are by finite differences "
             "of the gradient, so they take longer; no excited states.")
MP2_NOTE = "Single-point energies only; the cost grows as about N\u2075 with the size of the basis."
LRC_NOTE = ("Range-separated: worth it for charge-transfer excitations, anions and long chains. "
            "No density fitting, no D3(BJ); frequencies take longer and the integrals need twice the memory.")
SOLVENTS = ["None", "Water", "Methanol", "Ethanol", "Acetonitrile", "DMSO",
            "Chloroform", "Toluene", "Hexane", "Custom"]


class EcceUnrestrictedRadio(wx.RadioButton):
    """The "Unrestricted" radio button as a stored setting, true when chosen.

    Behaves like EcceCheckBox (same stored value) so the generated deck is
    unchanged; its partner radio is the restricted choice."""

    def __init__(self, parent, partner, label, name):
        wx.RadioButton.__init__(self, parent, -1, label, name=name)
        self.parent = parent
        self.partner = partner
        self.save = self.default = False
        self.export = 1
        self.parent.Settings.append(self)
        self.partner.SetValue(True)
        self.Bind(wx.EVT_RADIOBUTTON, self.OnChanges)
        self.partner.Bind(wx.EVT_RADIOBUTTON, self.OnChanges)

    def SetValue(self, value):
        wx.RadioButton.SetValue(self, bool(value))
        self.partner.SetValue(not value)

    def Reset(self):
        if self.NotDefault():
            self.SetValue(self.default)
            e = wx.CommandEvent()
            e.SetEventObject(self)
            self.parent.OnChanges(e)

    def Save(self):
        self.save = self.GetValue()

    def NotDefault(self):
        return self.default != self.GetValue()

    def NotSaved(self):
        return self.save != self.GetValue()

    def OnChanges(self, event):
        # Either button reports the setting, which only this one exports.
        event.SetEventObject(self)
        self.parent.OnChanges(event)

    def ExportSetting(self):
        needExport = 1
        return self.GetName() + "|" + str(int(self.GetValue())) + "||" + \
               str(int(self.IsEnabled())) + "|" + str(needExport) + \
               "|toggle_input"


class EcceqmTheoryFrame(EcceFrame):
    def __init__(self, parent, title, app, helpURL=""):
        EcceFrame.__init__(self, parent, title)
        panel = EcceqmTheoryPanel(self, helpURL)
        self.Finalize()


class EcceqmTheoryPanel(EccePanel):
    def __init__(self, parent, helpURL=""):
        EccePanel.__init__(self, parent, helpURL)

        self.lrcNote = None
        self.metaNote = None
        if EcceGlobals.Category == "DFT":
            dftSizer = EcceBoxSizer(self, label="DFT Functional", cols=1)
            self.xcFunc = EcceComboBox(self,
                                       choices=XC_FUNCTIONALS,
                                       name="ES.Theory.DFT.XCFunctionals",
                                       default=XC_FUNCTIONALS.index(XC_DEFAULT),
                                       label="Functional:",
                                       export=1)
            dftSizer.AddWidget(self.xcFunc)
            self.lrcNote = wx.StaticText(self, label=LRC_NOTE)
            self.lrcNote.Wrap(360)
            dftSizer.AddWidget(self.lrcNote)
            self.metaNote = wx.StaticText(self, label=META_NOTE)
            self.metaNote.Wrap(360)
            dftSizer.AddWidget(self.metaNote)
            self.panelSizer.Add(dftSizer)

        # MP2 (frozen core and fitting are the engine defaults, so a stored 0
        # for "all electrons" and a stored 1 for fitting are the defaults too).
        if EcceGlobals.Category == "MP2":
            mp2Sizer = EcceBoxSizer(self, label="MP2", cols=1)
            mp2Sizer.AddWidget(EcceCheckBox(self,
                                            label=" Correlate all electrons (default: frozen core)",
                                            name="ES.Theory.ECCEQM.MP2AllElectrons",
                                            default=False,
                                            export=1))
            mp2Sizer.AddWidget(EcceCheckBox(self,
                                            label=" Density-fitted MP2 (RI-MP2 where a fitting set exists)",
                                            name="ES.Theory.ECCEQM.MP2Fitting",
                                            default=True,
                                            export=1))
            note = wx.StaticText(self, label=MP2_NOTE)
            note.Wrap(360)
            mp2Sizer.AddWidget(note)
            self.panelSizer.Add(mp2Sizer)

        # Restricted by default for every multiplicity, as in Gaussian and
        # ORCA; MP2 keeps the choice greyed (an open-shell MP2 is UMP2).  The
        # broken-symmetry box (ai.ecceqm writes guess_mix) needs Unrestricted.
        # Two radio buttons so the default is visible, not an unticked box.
        orbSizer = EcceBoxSizer(self, label="Open shells", cols=1)
        self.restricted = wx.RadioButton(self,
                                         label="Restricted (RHF/RKS; ROHF/ROKS for open shells)",
                                         style=wx.RB_GROUP)
        self.unrestricted = EcceUnrestrictedRadio(self, self.restricted,
                                                  label="Unrestricted (UHF/UKS)",
                                                  name="ES.Theory.ECCEQM.Unrestricted")
        self.closedNote = wx.StaticText(self,
                                        label="An unrestricted singlet usually falls back to the restricted solution, unless:")
        self.broken = EcceCheckBox(self,
                                   label=" Broken-symmetry singlet (diradical, stretched bond)",
                                   name="ES.Theory.ECCEQM.BrokenSymmetry",
                                   default=False,
                                   export=1)
        self.brokenNote = wx.StaticText(self,
                                        label="Starts from broken symmetry; keeps that solution if it is lower in energy.")
        orbSizer.AddWidget(self.restricted)
        orbSizer.AddWidget(self.unrestricted)
        orbSizer.AddWidget(self.closedNote)
        orbSizer.AddWidget(self.broken)
        orbSizer.AddWidget(self.brokenNote)
        self.panelSizer.Add(orbSizer)
        #  Own keys here and in ecceqmruntype.py: another code's limit, with
        #  that code's default, must not come along when the code is changed.
        scfSizer = EcceBoxSizer(self, label="SCF", cols=1)
        scfSizer.AddWidget(EcceSpinCtrl(self,
                                        hardRange="[1..)",
                                        softRange="[1..1000]",
                                        name="ES.Theory.ECCEQM.MaxIterations",
                                        default=150,
                                        label="Max. SCF iterations:",
                                        export=1))
        scfSizer.AddWidget(EcceCheckBox(self,
                                        label=" Keep every SCF step (teaching)",
                                        name="ES.Theory.ECCEQM.Trace",
                                        default=False,
                                        export=1))
        self.panelSizer.Add(scfSizer)
        # Mulliken charges are always printed; these add to them.
        chgSizer = EcceBoxSizer(self, label="Extra atomic charges", cols=1)
        for label, name in ((" Löwdin", "ES.Theory.ECCEQM.Loewdin"),
                            (" CHELPG (fitted to the electrostatic potential)",
                             "ES.Theory.ECCEQM.CHELPG"),
                            (" Merz-Kollman (fitted to the electrostatic potential)",
                             "ES.Theory.ECCEQM.MK")):
            chgSizer.AddWidget(EcceCheckBox(self, label=label, name=name,
                                            default=False, export=1))
        self.panelSizer.Add(chgSizer)
        locSizer = EcceBoxSizer(self, label="Orbitals", cols=1)
        self.virtuals = EcceComboBox(self,
                                     choices=["Canonical", "Improved (IVO)"],
                                     name="ES.Theory.ECCEQM.Virtuals",
                                     default=0,
                                     label="Virtual orbitals:",
                                     export=1)
        locSizer.AddWidget(self.virtuals)
        self.panelSizer.Add(locSizer)
        # Grimme D3(BJ); there are no published parameters for SVWN.
        dispSizer = EcceBoxSizer(self, label="Dispersion correction", cols=1)
        self.dispersion = EcceCheckBox(self, label=" D3(BJ) (Grimme, Becke-Johnson damping)",
                                       name="ES.Theory.ECCEQM.Dispersion",
                                       default=False, export=1)
        dispSizer.AddWidget(self.dispersion)
        self.panelSizer.Add(dispSizer)
        # TDA (CIS with Hartree-Fock) or the full equations.  Greyed where ecce-qm refuses them.
        self.excited = None
        if EcceGlobals.RunType != "IRC":
            excSizer = EcceBoxSizer(self, label="Excited States", cols=1)
            self.excited = EcceCheckBox(self, label=" Calculate excited states",
                                        name="ES.Theory.TDDFT.Use",
                                        default=False, export=1)
            excSizer.AddWidget(self.excited)
            self.nStates = EcceSpinCtrl(self,
                                        hardRange="[1..)",
                                        softRange="[1..50]",
                                        name="ES.Theory.TDDFT.NStates",
                                        default=10,
                                        label="Number of states:",
                                        export=1)
            excSizer.AddWidget(self.nStates)
            self.stateSpin = EcceComboBox(self,
                                          choices=["Singlets", "Triplets",
                                                   "Singlets and triplets"],
                                          name="ES.Theory.TDDFT.Spin",
                                          default=0,
                                          label="Spin:",
                                          export=1)
            excSizer.AddWidget(self.stateSpin)
            self.stateMethod = EcceComboBox(self,
                                            choices=["Tamm-Dancoff (TDA, CIS)",
                                                     "Full (TD-DFT, TD-HF)"],
                                            name="ES.Theory.ECCEQM.ExcitedMethod",
                                            default=0,
                                            label="Method:",
                                            export=1)
            excSizer.AddWidget(self.stateMethod)
            excSizer.AddWidget(wx.StaticText(self,
                                             label="Unrestricted (needed for an open shell): one list of states. No solvent, no IVO orbitals."))
            self.panelSizer.Add(excSizer)
        # Fitted Coulomb and exchange (#1472); ecce-qm refuses a basis set
        # without a suitable fitting set.
        fitSizer = EcceBoxSizer(self, label="Speed", cols=1)
        self.fitting = EcceCheckBox(self, label=" Density fitting (faster; slightly different total energy)",
                                        name="ES.Theory.ECCEQM.DensityFitting",
                                        default=False, export=1)
        fitSizer.AddWidget(self.fitting)
        self.panelSizer.Add(fitSizer)
        # CPCM implicit solvent, all run types except Raman (warned about by
        # the Calculation Editor and the Launcher, which see the Raman tick).
        solvSizer = EcceBoxSizer(self, label="Solvent", cols=1)
        self.solvent = EcceComboBox(self,
                                    choices=SOLVENTS,
                                    name="ES.Theory.ECCEQM.Solvent",
                                    default=0,
                                    label="Solvent:",
                                    export=1)
        solvSizer.AddWidget(self.solvent)
        self.epsilon = EcceFloatInput(self,
                                      name="ES.Theory.ECCEQM.Epsilon",
                                      default=78.4,
                                      hardRange="[1..)",
                                      softRange="[1.5..110]",
                                      label="Dielectric constant (Custom):",
                                      export=1)
        solvSizer.AddWidget(self.epsilon)
        self.panelSizer.Add(solvSizer)
        self.panelSizer.SetMinSize(wx.Size(380, -1))

        self.AddButtons()

    def OnChanges(self, event):
        # The onedit rules of the .dlg, on an edit only: broken symmetry needs
        # unrestricted orbitals, so each choice follows the other.
        also = None
        source = event.GetEventObject() if event is not None else None
        if source is self.broken and self.broken.GetValue() and not self.unrestricted.GetValue():
            self.unrestricted.SetValue(True)
            also = self.unrestricted
        elif source is self.unrestricted and not self.unrestricted.GetValue() and self.broken.GetValue():
            self.broken.SetValue(False)
            also = self.broken
        EccePanel.OnChanges(self, event)
        if also is not None:
            e = wx.CommandEvent()
            e.SetEventObject(also)
            EccePanel.OnChanges(self, e)

    def CheckDependency(self):
        openShell = EcceGlobals.SpinMultiplicity > 1
        mp2 = EcceGlobals.Category == "MP2"
        # An open-shell MP2 is always unrestricted (ai.ecceqm writes ump2).
        self.restricted.Enable(not mp2)
        self.unrestricted.Enable(not mp2)
        self.virtuals.Enable(not mp2)
        self.solvent.Enable(not mp2)
        self.broken.Enable(not openShell)
        for widget in (self.closedNote, self.broken, self.brokenNote):
            widget.Show(not openShell)
        solvent = self.solvent.GetValue()
        lrc = EcceGlobals.Category == "DFT" and self.xcFunc.GetValue() in RANGE_SEPARATED
        if self.lrcNote:
            self.lrcNote.Show(lrc)
        meta = EcceGlobals.Category == "DFT" and self.xcFunc.GetValue() in META_GGA
        if self.metaNote:
            self.metaNote.Show(meta)
        self.fitting.Enable(not lrc)
        if self.excited:
            offered = (not meta and not mp2 and (not openShell or self.unrestricted.GetValue()) and
                       self.virtuals.GetValue() == "Canonical" and solvent == "None")
            wanted = offered and self.excited.GetValue()
            self.excited.Enable(offered)
            self.nStates.Enable(wanted)
            # Unrestricted orbitals give one list of states, whatever their spin.
            self.stateSpin.Enable(wanted and not openShell and not self.unrestricted.GetValue() and
                                  not self.broken.GetValue())
            self.stateMethod.Enable(wanted)
        self.epsilon.Enable(solvent == "Custom" and not mp2)
        svwn = EcceGlobals.Category == "DFT" and self.xcFunc.GetValue() == "SVWN"
        self.dispersion.Enable(not svwn and not lrc and not mp2)
        self.Layout()


frame = EcceqmTheoryFrame(None,
                          title="ECCE-QM Editor: Theory Details",
                          app=app,
                          helpURL="")
