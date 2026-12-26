from templates import *

# MIT first; the ASL models get a licence notice when chosen.
MODELS = ["medium-mpa-0", "medium-0b3", "small", "medium", "large",
          "medium-omat-0 (ASL)", "small-omat-0 (ASL)",
          "mace-matpes-pbe-0 (ASL)", "mace-matpes-r2scan-0 (ASL)"]

PROGRAMS = ["ECCE-ML (included)", "Python environment"]
DEVICES = ["Automatic", "Processor", "Graphics card (NVIDIA)"]


# Stored values without a program are from before the choice: Python ran them.
def StoredWithoutProgram():
    if EcceGlobals.RestoreFlag != "GUIValues":
        return False
    try:
        with open(EcceGlobals.FdIn) as stored:
            keys = [f[0] for f in (line.split("|") for line in stored)
                    if len(f) > 1 and f[1].strip()]
    except IOError:
        return False
    return "ES.Theory.MLP.Model" in keys and "ES.Theory.MLP.Program" not in keys


class MlpTheoryFrame(EcceFrame):
    def __init__(self, parent, title, app, helpURL=""):
        EcceFrame.__init__(self, parent, title)
        panel = MlpTheoryPanel(self, helpURL)
        self.Finalize()


class MlpTheoryPanel(EccePanel):
    def __init__(self, parent, helpURL=""):
        EccePanel.__init__(self, parent, helpURL)

        programSizer = EcceBoxSizer(self, label="Program", cols=1)
        self.program = EcceComboBox(self,
                                    choices=PROGRAMS,
                                    name="ES.Theory.MLP.Program",
                                    default=1 if StoredWithoutProgram() else 0,
                                    label="Program:",
                                    export=1)
        programSizer.AddWidget(self.program)
        self.device = EcceComboBox(self,
                                   choices=DEVICES,
                                   name="ES.Theory.MLP.Device",
                                   default=0,
                                   label="Compute on:",
                                   export=1)
        programSizer.AddWidget(self.device)
        self.deviceNote = wx.StaticText(self,
            label="The graphics card computes in single precision only.\n"
                  "With float64 the processor computes.")
        programSizer.AddWidget(self.deviceNote)
        self.panelSizer.Add(programSizer)

        # The Python environment downloads the weights on first use; ai.mlp drops the
        # " (ASL)" tag from the menu entry.
        modelSizer = EcceBoxSizer(self, label="Model", cols=1)
        self.model = EcceComboBox(self,
                                  choices=MODELS,
                                  name="ES.Theory.MLP.Model",
                                  default=0,
                                  label="MACE model:",
                                  export=1)
        modelSizer.AddWidget(self.model)
        self.modelNote = wx.StaticText(self,
            label="ECCE-ML reads the model file from the folder .cache/mace in the home folder.\n"
                  "The help page on MLP (MACE) lists the files and their download pages.")
        modelSizer.AddWidget(self.modelNote)
        self.aslNote = wx.StaticText(self,
            label="This model is under the Academic Software License:\n"
                  "no commercial use.")
        modelSizer.AddWidget(self.aslNote)
        self.precision = EcceComboBox(self,
                                      choices=["float32", "float64"],
                                      name="ES.Theory.MLP.Precision",
                                      default=0,
                                      label="Precision:",
                                      export=1)
        modelSizer.AddWidget(self.precision)
        self.dispersion = EcceCheckBox(self,
                                       label=" D3 dispersion",
                                       name="ES.Theory.MLP.Dispersion",
                                       default=False,
                                       export=1)
        modelSizer.AddWidget(self.dispersion)
        self.dispersionNote = wx.StaticText(self,
            label="With the Python environment, D3 needs its package torch-dftd.")
        modelSizer.AddWidget(self.dispersionNote)
        self.panelSizer.Add(modelSizer)

        self.AddButtons()

    def CheckDependency(self):
        self.aslNote.Show("ASL" in self.model.GetValue())
        python = self.program.GetValue() == PROGRAMS[1]
        self.dispersionNote.Show(python and self.dispersion.GetValue())
        self.modelNote.Show(not python)
        self.device.Enable(not python)
        self.deviceNote.Show(not python and self.device.GetValue() == DEVICES[2] and
                             self.precision.GetValue() == "float64")
        self.Layout()


frame = MlpTheoryFrame(None,
                       title="ECCE MLP (MACE) Editor: Theory Details",
                       app=app,
                       helpURL="")
