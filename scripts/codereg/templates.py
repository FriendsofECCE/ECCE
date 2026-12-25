"""
Simplifies the creation of Ecce-styled wx GUI objects.
Also defines some helper functions dealing with ranges.
"""


# First: it handles a missing wxPython.
from globals import *
import wx
import wx.lib.scrolledpanel
import re
import string
import webbrowser
import os
import math



def GetRangeBounds(range):
    """Based on a string representation of a numeric range, a tuple is returned
    giving the lower and upper limits of the range as numeric values.  If the
    range string has omitted either limit, that limit is returned as a None
    object."""
    #check for a blank string argument, which is allowed
    if not range: return None, None

    #parse range into its different components
    #once dived in half, slice out the number portions of the range
    try: minString, maxString = range.split("..")
    except ValueError: raise ValueError("BadRangeFormat")
    minString = minString[1:]   #removes [ or ( from front of min
    maxString = maxString[:-1]  #removes ] or ) from back of max

    #this function works the same whether the range is using float or
    #integer values
    lower = None
    upper = None
    try: lower = int(minString)
    except ValueError:
        try: lower = float(minString)
        except ValueError: lower = None
    try: upper = int(maxString)
    except ValueError:
        try: upper = float(maxString)
        except ValueError: upper = None
    return lower, upper



def InRange(range, value):
    """Based on a string representation of a numeric range, value is checked to
    make sure it falls within range.  The range is expected to be in the format
    [lower..upper] where lower or upper can be integers, floats, or left out
    entirely.  The brackets can also be replaced with parenthesis to represent
    an open set instead of the closed set."""

    #need to preset some variables so that they are in scope for later use
    ret = True
    temp_val = None
    maxVal = None
    minVal = None

    if EcceGlobals.DebugFlag == "DebugOn":
        print("Value in check range ", value)

    #clear message
    EcceGlobals.Message = ""

    #this function works the same whether the range/value is using float or
    #integer values
    try:
        temp_val = int(str(value))
    except ValueError:
        try:
            temp_val = float(str(value))
        except ValueError:
            raise ValueError("BadRangeValue")

    minVal, maxVal = GetRangeBounds(range)

    if minVal != None:
        if range[0] == "(":
            if temp_val <= minVal:
                EcceGlobals.Message = "greater than %s." % str(minVal)
                ret = False
        elif range[0] == "[":
            if temp_val < minVal:
                EcceGlobals.Message = "greater than or equal to %s."%str(minVal)
                ret = False
        else: raise ValueError("BadRangeFormat")

    if maxVal != None:
        if range[-1] == ")":
            if temp_val >= maxVal:
                EcceGlobals.Message = "less than %s." % str(maxVal)
                ret = False
        elif range[-1] == "]":
            if temp_val > maxVal:
                EcceGlobals.Message = "less than or equal to %s." % str(maxVal)
                ret = False
        else: raise ValueError("BadRangeFormat")

    return ret





def shownUnit(unit):
    # unitString is compared with the unit stored in the calculation, so only
    # the label shows the real signs.
    unit = unit.replace("Angstroms", "\u00c5").replace("Angstrom", "\u00c5")
    unit = unit.replace("^2", "\u00b2")
    return re.sub(r"(?<![A-Za-z])A$|(?<=/)A(?![A-Za-z])", "\u00c5", unit)


class EcceFrame(wx.Frame):
    """Ecce styled wxFrame."""

    def __init__(self, parent, title, id=-1):
        # wx.RESIZE_BOX doesn't exist in Phoenix (a legacy, effectively
        # Windows-only decorative style bit Classic had; there's no
        # separate "resize box" concept from RESIZE_BORDER on GTK either
        # way, so dropping it changes nothing here).  Resizable from the
        # start: GTK ignores RESIZE_BORDER added after the window is created.
        wx.Frame.__init__(self, parent, id, title,
                          style = wx.DEFAULT_FRAME_STYLE & ~wx.MAXIMIZE_BOX)

        self.SetFont(EcceGlobals.FontDefault)
        wx.ToolTip.Enable(EcceGlobals.ShowTip)


    def Finalize(self):
        if EcceGlobals.RestoreFlag != "NO_GUIValues":
            # Frame.Fit() would use the (small) minimum size.
            if hasattr(self, "TargetSize"):
                self.SetClientSize(self.TargetSize)
            else:
                self.Fit()
            self.PlaceOverEditor()
            self.Show(True)
            app.MainLoop()
        else:
            self.Destroy()

    def PlaceOverEditor(self):
        # Centred on the editor that started us, clamped to its screen.
        try:
            x, y, w, h = [int(v) for v in
                          os.environ["ECCE_EDITOR_RECT"].split(",")]
        except (KeyError, ValueError):
            return
        size = self.GetSize()
        px, py = x + (w - size.width) // 2, y + (h - size.height) // 2
        n = wx.Display.GetFromPoint(wx.Point(x + w // 2, y + h // 2))
        if n != wx.NOT_FOUND:
            area = wx.Display(n).GetClientArea()
            px = max(area.x, min(px, area.x + area.width - size.width))
            py = max(area.y, min(py, area.y + area.height - size.height))
        self.SetPosition(wx.Point(px, py))



class EccePanelSizer(wx.BoxSizer):
    """Ecce styled wxBoxSizer for use as the main sizer of an EccePanel."""

    def __init__(self):
        wx.BoxSizer.__init__(self, wx.VERTICAL)


    def Add(self, window, flag = EcceGlobals.FlagDefault|wx.EXPAND,
            border = 1):
        wx.BoxSizer.Add(self, window, 0, flag, border)



class EcceLineSeparator(wx.BoxSizer):
    """Ecce styled line separator."""
    
    def __init__(self, parent):
        wx.BoxSizer.__init__(self, wx.HORIZONTAL)
        self.Add(wx.StaticLine(parent),
                 proportion = 1,
                 flag = wx.ALIGN_CENTER_VERTICAL|wx.TOP|wx.BOTTOM,
                 border = EcceGlobals.BorderDefault)



class EcceLineLabelSeparator(wx.BoxSizer):
    """Ecce styled line separator with a label."""

    def __init__(self, parent, label):
        wx.BoxSizer.__init__(self, wx.HORIZONTAL)
        self.Add(wx.StaticLine(parent, 
                               # wx.StaticLine_GetDefaultSize() (Classic's
                               # module-level static-method naming) is
                               # wx.StaticLine.GetDefaultSize() in Phoenix.
                               size = (10, wx.StaticLine.GetDefaultSize())),
                 proportion = 0,
                 flag = EcceGlobals.FlagDefault,
                 border = 0)
        self.Add(wx.StaticText(parent, label = label),
                 proportion = 0,
                 flag = EcceGlobals.FlagDefault,
                 border = EcceGlobals.BorderDefault)
        self.Add(wx.StaticLine(parent),
                 proportion = 1, #stretch to fill rest of horz. space
                 flag = EcceGlobals.FlagDefault|wx.EXPAND,
                 border = 0)



class EcceSpacer(wx.Size):
    """Ecce styled size."""

    def __init__(self, parent, width = 0, height = 0):
        wx.Size.__init__(self, width, height)



class EcceBoxSizer(wx.BoxSizer):
    """
    The style of EcceBoxSizer is defined as this:
    0       show line separator with the label in it.
    1       do not show line separator nor the label
    2       show a bounding box with label
    """

    def __init__(self, parent, label="", cols=1, style = 0):
        wx.BoxSizer.__init__(self, wx.VERTICAL)

        if (style == 0):
            titleBarSizer = wx.BoxSizer(wx.HORIZONTAL)
            if label == "":
                titleBarSizer.Add(wx.StaticLine(parent),
                                  proportion = 1)
            else:
                titleBarSizer.Add(wx.StaticLine(parent, size = (10, -1)),
                                  proportion = 0,
                                  flag = wx.ALIGN_CENTER,
                                  border = 0)
                titleBarSizer.Add(wx.StaticText(parent, label = label),
                                  proportion = 0,
                                  flag = wx.ALIGN_CENTER|wx.ALL,
                                  border = 2)
                titleBarSizer.Add(wx.StaticLine(parent),
                                  proportion = 1,
                                  flag = wx.ALIGN_CENTER,
                                  border = 0)

            wx.BoxSizer.Add(self, titleBarSizer, 0, wx.EXPAND, 0)
                
        if (style == 0 or style == 1):
            self.gridSizer = wx.FlexGridSizer(rows = 0, cols = cols, vgap = 0,
                                              hgap = EcceGlobals.BorderDefault)
            wx.BoxSizer.Add(self, self.gridSizer, proportion = 1,
                            flag = EcceGlobals.FlagDefault|wx.EXPAND,
                            border = 0)
        elif (style == 2):
            staticBox = wx.StaticBox(parent, id = -1, label = label)
            boxSizer = wx.StaticBoxSizer(staticBox, wx.VERTICAL)
            self.gridSizer = wx.FlexGridSizer(rows = 0, cols = cols, vgap = 0,
                                              hgap = EcceGlobals.BorderDefault)
            boxSizer.Add(self.gridSizer, proportion = 1,
                         flag = EcceGlobals.FlagDefault|wx.EXPAND, border = 0)
            wx.BoxSizer.Add(self, boxSizer, proportion = 1, flag = wx.EXPAND,
                            border = 0)


    def AddWidget(self, widget, flag=EcceGlobals.FlagDefault,
                  border=EcceGlobals.BorderDefault):
        self.gridSizer.Add(widget, proportion = 0, flag = flag, border = border)


    def AddSpace(self):
        # Phoenix has no "item" keyword on Sizer.Add() -- the spacer size
        # tuple has to be passed positionally for SIP's wx.Size
        # conversion to apply.
        self.gridSizer.Add((0, 0), proportion = 0,
                           flag = EcceGlobals.FlagDefault,
                           border = EcceGlobals.BorderDefault)



class EcceHBoxSizer(wx.BoxSizer):
    """Ecce styled wxBoxSizer oriented horizontal."""

    def __init__(self):
        wx.BoxSizer.__init__(self, wx.HORIZONTAL)


    def AddWidget(self, widget, flag = EcceGlobals.FlagDefault, 
                  border = EcceGlobals.BorderDefault):
        wx.BoxSizer.Add(self, widget, proportion = 0, flag = flag, 
                        border = border)



class EcceVBoxSizer(wx.BoxSizer):
    """Ecce styled wxBoxSizer oriented vertical."""

    def __init__(self):
        wx.BoxSizer.__init__(self, wx.VERTICAL)


    def AddWidget(self, widget, flag = EcceGlobals.FlagDefault, 
                  border = EcceGlobals.BorderDefault):
        wx.BoxSizer.Add(self, widget, proportion = 0, flag = flag, 
                        border = border)



class EcceLineLabelHBoxSizer(wx.StaticBoxSizer):
    """Ecce styled wxBoxSizer with border and label oriented horizontally."""

    def __init__(self, parent, label = ""):
        staticBox = wx.StaticBox(parent, label = label)
        wx.StaticBoxSizer.__init__(self, staticBox, wx.HORIZONTAL)


    def AddWidget(self, widget, flag = EcceGlobals.FlagDefault, 
                  border = EcceGlobals.BorderDefault):
        wx.BoxSizer.Add(self, widget, proportion = 0, flag = flag, 
                        border = border)



class EcceLineLabelVBoxSizer(wx.StaticBoxSizer):
    """Ecce styled wxBoxSizer with border and label oriented horizontally."""

    def __init__(self, parent, label = ""):
        staticBox = wx.StaticBox(parent, label = label)
        wx.StaticBoxSizer.__init__(self, staticBox, wx.VERTICAL)


    def AddWidget(self, widget, flag = EcceGlobals.FlagDefault, 
                  border = EcceGlobals.BorderDefault):
        wx.BoxSizer.Add(self, widget, proportion = 0, flag = flag, 
                        border = border)


class EcceSubPanel(wx.Panel):
    """Ecce styled wxPanel for use within dialogs."""

    def __init__(self, parent):
        wx.Panel.__init__(self, parent, id = -1, style = wx.TAB_TRAVERSAL)
        self.SetFont(EcceGlobals.FontDefault)
        self.Settings = parent.Settings
        self.CheckButtonEnables = parent.CheckButtonEnables
        self.OnChanges = parent.OnChanges
        self.SetStatusText = parent.SetStatusText


class EccePanel(wx.lib.scrolledpanel.ScrolledPanel):
    """Ecce styled top-level wxPanel.

    Scrolls its settings when they are taller than the display allows; the
    message box and the buttons sit in a footer that always stays in view
    (#189).
    """

    # What a window manager adds around the client area (title bar, border,
    # shadow); a bare X server shows none, so it cannot be measured before
    # the window is mapped.  Generous, because a dialog that ends a few
    # pixels past the screen has no title-bar-free way to be moved up (#351).
    TitleReserve = 56
    MinSettingsHeight = 150
    MinSettingsWidth = 300

    def __init__(self, parent, helpURL=""):
        wx.lib.scrolledpanel.ScrolledPanel.__init__(
            self, parent, id = -1, style = wx.TAB_TRAVERSAL)
        self.helpURL = helpURL
        self.panelSizer = EccePanelSizer()
        self.SetSizer(self.panelSizer)
        self.SetFont(EcceGlobals.FontDefault)
        self.Settings = []

        parent.Bind(wx.EVT_CLOSE, self.OnClose)
        parent.Bind(wx.EVT_SHOW, self.OnShow)


    def OnShow(self, event):
        # wx.ShowEvent.GetShow() was renamed IsShown() in Phoenix.
        if event.IsShown():
            self.CheckDependency()
            self.SetFocus()


    def AddButtons(self):
        # The footer is the frame's, not this panel's, so it does not scroll.
        self.footer = wx.Panel(self.GetParent(), style = wx.TAB_TRAVERSAL)
        self.footer.SetFont(EcceGlobals.FontDefault)
        self.footerSizer = EccePanelSizer()
        self.footer.SetSizer(self.footerSizer)
        frameSizer = wx.BoxSizer(wx.VERTICAL)
        frameSizer.Add(self, 1, wx.EXPAND)
        frameSizer.Add(self.footer, 0, wx.EXPAND)
        self.GetParent().SetSizer(frameSizer)

        # message box
        self.msg = wx.TextCtrl(self.footer, size=wx.Size(-1, 65),
                               style = wx.TE_MULTILINE|wx.TE_WORDWRAP|
                               wx.TE_READONLY)
        self.msg.SetBackgroundColour(EcceGlobals.ReadonlyColour)
        # A message line, not a text field to type in: the arrow pointer,
        # not the text cursor, over it.
        self.msg.SetCursor(wx.Cursor(wx.CURSOR_ARROW))
        self.colorTimer = wx.Timer(self.msg, 1)
        self.messageTimer = wx.Timer(self.msg, 2)
        self.msg.Bind(wx.EVT_TIMER, self.OnColorTimer, self.colorTimer, 1)
        self.msg.Bind(wx.EVT_TIMER, self.OnMessageTimer, self.messageTimer, 2)
        self.footerSizer.Add(self.msg)
        
        # buttons
        buttonSizer = wx.BoxSizer(wx.HORIZONTAL)
        # See AddSpace() above re: no "item" keyword in Phoenix.
        buttonSizer.Add((0,0), proportion =EcceGlobals.ProportionDefault,
                        flag = EcceGlobals.FlagDefault, border = 0)

        self.closeButton = wx.Button(self.footer, label = "Close")
        self.closeButton.SetToolTip(wx.ToolTip("close window"))
        self.closeButton.Bind(wx.EVT_BUTTON, self.OnClose)

        if wx.Platform == '__WXMSW__':
            buttonSizer.Add(self.closeButton, proportion = 0,
                            flag = wx.ALL, border = EcceGlobals.BorderDefault)
        else:
            buttonSizer.Add(self.closeButton, proportion = 0, flag = wx.TOP,
                            border = EcceGlobals.BorderDefault)
            buttonSizer.Add((0,0), proportion = EcceGlobals.ProportionDefault,
                            flag = EcceGlobals.FlagDefault, border = 0)

        self.resetButton = wx.Button(self.footer, label = "Reset")
        self.resetButton.SetToolTip(wx.ToolTip("Restore default settings"))
        self.resetButton.Bind(wx.EVT_BUTTON, self.OnResetButton)

        if wx.Platform == '__WXMSW__':
            buttonSizer.Add(self.resetButton, proportion = 0, flag = wx.ALL,
                            border = EcceGlobals.BorderDefault)
        else:
            buttonSizer.Add(self.resetButton, proportion = 0, flag = wx.TOP,
                            border = EcceGlobals.BorderDefault)
            buttonSizer.Add((0,0), proportion = EcceGlobals.ProportionDefault,
                            flag = EcceGlobals.FlagDefault, border = 0)
        
        if self.helpURL:
            self.helpButton = wx.Button(self.footer, label = "Help")
            self.helpButton.Bind(wx.EVT_BUTTON, self.OnHelpButton)
            if wx.Platform == '__WXMSW__':
                buttonSizer.Add(self.helpButton, proportion = 0, flag = wx.ALL,
                                border = EcceGlobals.BorderDefault)
            else:
                buttonSizer.Add(self.helpButton, proportion = 0, flag = wx.TOP,
                                border = EcceGlobals.BorderDefault)
                buttonSizer.Add((0,0), 
                                proportion = EcceGlobals.ProportionDefault,
                                flag = EcceGlobals.FlagDefault, border = 0)
            
        self.footerSizer.Add(buttonSizer, border = 0)
        self.FinalizeSetting()


    def FitToScreen(self):
        """Size the settings area to its content, but to no more than the
        display leaves above the footer; scroll the rest."""
        frame = self.GetParent()
        index = wx.Display.GetFromWindow(frame)
        area = wx.Display(index if index != wx.NOT_FOUND else 0).GetClientArea()
        footer = self.footer.GetSizer().GetMinSize()
        # A scrolled window's natural size is its sizer's, not its own.
        natural = self.panelSizer.GetMinSize()
        self.Natural = natural

        capHeight = area.height - self.TitleReserve - footer.y
        capWidth = area.width - 16
        bar = wx.SystemSettings.GetMetric(wx.SYS_VSCROLL_X)
        width, height = natural.x, natural.y
        if height > capHeight:
            height = capHeight
            width += bar
        width = min(max(width, footer.x), capWidth)
        height = max(height, self.MinSettingsHeight)

        # Always resizable, and the settings area may shrink well below its
        # content (it scrolls), so a short screen or a small window never
        # pushes the footer buttons out of view.
        frame.SetWindowStyleFlag(frame.GetWindowStyleFlag() | wx.RESIZE_BORDER)
        self.SetMinSize(wx.Size(min(width, self.MinSettingsWidth),
                                min(height, self.MinSettingsHeight)))
        self.SetupScrolling(scroll_x = True, scroll_y = True,
                            rate_x = 10, rate_y = 10, scrollToTop = False)
        self.TargetSize = wx.Size(width, height + footer.y)
        frame.TargetSize = self.TargetSize
        frame.SetMinSize(frame.ClientToWindowSize(wx.Size(
            min(width, self.MinSettingsWidth),
            min(height, self.MinSettingsHeight) + footer.y)))
        frame.Layout()


    def GrowToContent(self):
        """A setting or note that has appeared makes the window larger; the
        window never shrinks by itself."""
        if not hasattr(self, "Natural") or not self.GetParent().IsShown():
            return
        before, self.Natural = self.Natural, self.panelSizer.GetMinSize()
        if self.Natural.x > before.x or self.Natural.y > before.y:
            frame = self.GetParent()
            size = frame.GetClientSize()
            self.FitToScreen()
            self.TargetSize.IncTo(size)
            if self.TargetSize != size:
                frame.SetClientSize(self.TargetSize)
                frame.SendSizeEvent()
                self.KeepOnScreen(frame)


    def KeepOnScreen(self, frame):
        index = wx.Display.GetFromWindow(frame)
        area = wx.Display(index if index != wx.NOT_FOUND else 0).GetClientArea()
        r = frame.GetRect()
        at = wx.Point(max(area.x, min(r.x, area.x + area.width - r.width)),
                      max(area.y, min(r.y, area.y + area.height - r.height)))
        if at != r.GetPosition():
            frame.Move(at)


    def Fit(self):
        # The panel's size follows the frame's here; asking the frame
        # to refit is what a change in content needs.
        if hasattr(self, "footer"):
            self.FitToScreen()
            self.GetParent().SetClientSize(self.TargetSize)
            self.GetParent().SendSizeEvent()
        else:
            wx.lib.scrolledpanel.ScrolledPanel.Fit(self)


    def OnChanges(self, event):
        # Destroying the frame after OnClose makes the focused field lose
        # focus; the link to the editor is closed by then.
        if getattr(EcceGlobals, "Closing", False):
            event.Skip()
            return
        self.CheckDependency()
        self.GrowToContent()
        if EcceGlobals.ReadOnlyFlag == "Writable":
            if EcceGlobals.PortOut != 0:
                widget = event.GetEventObject()
                if EcceGlobals.RestoreFlag == "NO_GUIValues":
                  EcceGlobals.BatchValues.append(widget.ExportSetting()+"\n")
                else:
                  EcceGlobals.Socket.send((widget.ExportSetting()+"\n").encode())
                self.CheckButtonEnables()
                event.GetEventObject().Save()
            else:
                self.SetStatusText("Calculation is read only.  Changes cannot "
                                   "be saved!", EcceGlobals.WARNING)
        event.Skip()


    def OnClose(self, event):
        if (EcceGlobals.ReadOnlyFlag == "Writable"):
            if EcceGlobals.PortOut != 0:
                # A value typed into the field that still has focus is only
                # sent when it loses focus, which comes after the link is
                # closed: send it first, or it is lost.
                widget = wx.Window.FindFocus()
                while widget is not None and not hasattr(widget, "ExportSetting"):
                    widget = widget.GetParent()
                if widget is not None and EcceGlobals.RestoreFlag != "NO_GUIValues":
                    EcceGlobals.Socket.send((widget.ExportSetting()+"\n").encode())
                    widget.Save()
                EcceGlobals.Socket.send("#CLOSING\n".encode())
        EcceGlobals.Closing = True
        if EcceGlobals.PortOut != 0:
            EcceGlobals.Socket.close()
        self.GetParent().Destroy()


    def OnResetButton(self, event):
        msg = wx.MessageDialog(self, "Hitting OK will set all parameters to "
                              "their default values.\nDo you want to continue?",
                              "Reset Defaults?", 
                              wx.OK|wx.CANCEL|wx.ICON_QUESTION|wx.STAY_ON_TOP)
        msg.SetFont(EcceGlobals.FontDefault)
        if msg.ShowModal() == wx.ID_OK:
            for setting in self.Settings:
                setting.Reset()
            self.CheckButtonEnables()
            self.CheckDependency()
            self.GrowToContent()
        event.Skip()


    def OnHelpButton(self, event):
        webbrowser.open(self.helpURL)
        event.Skip()


    def OnColorTimer(self, event):
        self.msg.SetBackgroundColour(EcceGlobals.ReadonlyColour)
        event.Skip()


    def OnMessageTimer(self, event):
        self.msg.SetValue("")
        event.Skip()


    def CheckButtonEnables(self):
        if not EcceGlobals.EventLoopStarted:
            return

        for setting in self.Settings:
            if setting.NotDefault():
                self.resetButton.Enable(True)
                break
        else:
            self.resetButton.Enable(False)


    def SetStatusText(self, message, severity = EcceGlobals.NORMAL):
        self.msg.SetValue(message)
        if severity in [EcceGlobals.WARNING, EcceGlobals.ERROR]:
            if severity == EcceGlobals.WARNING:
                self.msg.SetBackgroundColour(EcceGlobals.WarningColour)
            elif severity == EcceGlobals.ERROR:
                self.msg.SetBackgroundColour(EcceGlobals.ErrorColour)
            self.colorTimer.Start(EcceGlobals.ColorTimerLength, True)
        self.messageTimer.Start(EcceGlobals.MessageTimerLength, True)


    def SplitLegacyDispersion(self, name, value):
        # An ORCA functional stored as "PBE0 D3BJ" / "B3LYP-D3" becomes the
        # functional plus the Dispersion choice, so re-saving keeps both.
        # A grid keyword ("PBE0 DEFGRID3 D3BJ") is split off the same way.
        if name != "ES.Theory.DFT.XCFunctionals":
            return value
        disp = [x for x in self.Settings
                if x.GetName() == "ES.Theory.SCF.Dispersion"]
        grid = [x for x in self.Settings if x.GetName() == "ES.Theory.DFT.Grid"]
        func = [x for x in self.Settings if x.GetName() == name]
        if not func or value in func[0].combo.GetStrings():
            return value
        base, d, g = value, "", ""
        while base not in func[0].combo.GetStrings():
            m = re.match(r"^(.+)[ -](D3BJ|D3ZERO|D3\(0\)|D3|D4|DEFGRID[123])$",
                         base, re.IGNORECASE)
            if not m:
                break
            t = m.group(2).upper()
            if t.startswith("DEFGRID"):
                if g:
                    break
                g = t
            else:
                if d:
                    break
                d = t
            base = m.group(1)
        if base == value or base not in func[0].combo.GetStrings():
            return value
        if d and disp:
            self.legacyDispersion = True
            disp[0].SetValue("D3(0)" if d in ("D3", "D3ZERO") else d)
        if g and grid:
            self.legacyGrid = True
            grid[0].SetValue("DefGrid" + g[-1])
        return base

    def FinalizeSetting(self):
        # Settings left at their default because the stored unit differs.
        notRestored = []
        if (EcceGlobals.RestoreFlag == "GUIValues"):
            f = open(EcceGlobals.FdIn, "r")
            # An explicit RI choice wins regardless of restore-file order.
            hasRIMode = any(line.startswith("ES.Theory.SCF.RIMode|")
                            for line in f)
            f.seek(0)
            line = f.readline()
            while line:
                name = ""
                value = ""
                unit = ""
                active = ""
                requiredOnExport = ""
                valType = ""
                i = 0
                j = 0
                while i < len(line)-1:
                    if line[i] != "|":
                        if j == 0:
                            name = name + line[i]
                        elif j == 1:
                            value = value + line[i]
                        elif j == 2:
                            unit = unit + line[i]
                        elif j == 3:
                            active = active + line[i]
                        elif j == 4:
                            requiredOnExport = requiredOnExport + line[i]
                        elif j == 5:
                            valType = valType + line[i]
                    else:
                        j = j + 1
                    i = i + 1

                if (j == 5 and name == "ES.Theory.SCF.UseRIJCOSX" and
                        not hasRIMode and any(x.GetName() == "ES.Theory.SCF.RIMode"
                                              for x in self.Settings)):
                    name = "ES.Theory.SCF.RIMode"
                    value = "RIJCOSX" if value == "1" else "None"
                    valType = "menu_input"

                # line has been parsed, assign values (if line is intelligable)
                if j == 5 and (
                        (name == "ES.Theory.SCF.Dispersion" and
                         getattr(self, "legacyDispersion", False)) or
                        (name == "ES.Theory.DFT.Grid" and
                         getattr(self, "legacyGrid", False))):
                    # Already taken from the old functional name; the stored
                    # default must not override it.
                    pass
                elif j == 5:
                    if not [x for x in self.Settings
                            if x.GetName() == name]:
                        # Normal and expected: the stored GUIValues carry
                        # every key the calculation has ever had, including
                        # ones belonging to other categories' widgets that
                        # this dialog did not build. Logged rather than
                        # ignored because a key that is silently dropped here
                        # looks exactly like a dialog that failed to restore.
                        debug("restore %s: no widget of that name in this "
                              "dialog, ignored" % name)
                    for setting in self.Settings:
                        if (setting.GetName() == name):
                            # A persisted value is only meaningful in the unit
                            # it was saved under.  If the widget's unit has
                            # since changed, the stored NUMBER is in the old
                            # unit and applying it produces a silently wrong
                            # setting -- so keep the widget's own default
                            # instead.
                            #
                            # This is the other half of issue #77.  Removing
                            # SetUnit(unit) below fixed the stale *label*, but
                            # SetValue() still applied the stale *number*, so
                            # the two disagreed: an ORCA calc saved when
                            # Memory Per Core meant MB (orcatheory.py had
                            # default=1000, commit 6619e05) restored 1000 into
                            # the GB field it became in 78bb8d0, and ai.orca
                            # turned that into "%maxcore 1000000" -- 1 TB per
                            # core, from a dialog reading "1000 Gigabytes /
                            # core".  Confirmed live 2026-09-21 on a real ORCA
                            # job, with nothing typed into the field.
                            #
                            # That is the same 1000x silent error #77 was
                            # filed about, so failing back to the default is
                            # deliberate: losing a remembered value is a minor
                            # annoyance, generating a job request off by 1000x
                            # is not.  Fields with no unit (the majority) are
                            # unaffected, and so is any field whose unit has
                            # not changed.
                            storedUnit = unit.strip()
                            widgetUnit = getattr(setting, "unitString", "")
                            if widgetUnit is None:
                                widgetUnit = ""
                            widgetUnit = widgetUnit.strip()
                            # calced converts old memory units to plain
                            # "Gigabytes"; NWChem's widget adds " / core",
                            # which says what the number is per, not its
                            # unit, so compare without it.
                            if storedUnit.split(" / ")[0] == \
                               widgetUnit.split(" / ")[0]:
                                storedUnit = widgetUnit
                            if storedUnit and widgetUnit and \
                               storedUnit != widgetUnit:
                                debug("restore %s: SKIPPED stored value %r -- "
                                      "it was saved in %r but this widget now "
                                      "uses %r; keeping the widget default %r"
                                      % (name, value, storedUnit, widgetUnit,
                                         getattr(setting, "default", "?")))
                                notRestored.append(setting)
                                continue
                            debug("restore %s = %r (%s)"
                                  % (name, value, valType))
                            if valType == "integer_input":
                                setting.SetValue(int(value))
                                # Deliberately NOT setting.SetUnit(unit) here
                                # (issue #77): `unit` is whatever calced's
                                # GUIValues dump carried for this field, which
                                # can be stale persisted data from whenever
                                # this calc's settings were last saved -- e.g.
                                # a Gaussian MemorySize field saved before the
                                # GB-everywhere UX change would still say
                                # "Megawords" in that stored dump forever
                                # after, even though ged16theory.py's own
                                # constructor (the actual source of truth for
                                # what unit the generated input file's
                                # ##MemorySize##GB template slot expects) has
                                # said "Gigabytes" ever since. The value
                                # itself is legitimately meant to persist
                                # across sessions; the unit label isn't -- it
                                # should always reflect what this script's own
                                # widget was just constructed with, never a
                                # historical snapshot.
                            elif valType == "float_input" or \
                                 valType == "exponential_input":
                                setting.SetValue(value)
                                # See the integer_input case just above for
                                # why SetUnit(unit) is deliberately omitted.
                            elif valType == "toggle_input":
                                setting.SetValue(value == "1")
                            elif valType == "text_input":
                                setting.SetValue(value)
                            elif valType == "menu_input":
                                value = self.SplitLegacyDispersion(
                                    name, value)
                                # Gaussian's "Manual" solvent is now "Custom".
                                if name == "ES.Theory.SCF.Solvent" and \
                                   value == "Manual" and \
                                   "Custom" in setting.combo.GetStrings():
                                    value = "Custom"
                                # Old calcs stored "Water: 78.4 Debye";
                                # relative permittivity has no unit (#848).
                                if name == "ES.Theory.SCF.Solvent" and \
                                   value.endswith(" Debye"):
                                    value = value[:-len(" Debye")]
                                try:
                                    setting.SetValue(value)
                                except wx.core.PyAssertionError:
                                    ()
                            setting.Enable(active == "1")
                line = f.readline()
        # Save result
        for setting in self.Settings:
            setting.Save()
            if EcceGlobals.PortOut != 0:
                if EcceGlobals.RestoreFlag == "NO_GUIValues":
                  EcceGlobals.BatchValues.append(setting.ExportSetting()+"\n")
                else:
                  EcceGlobals.Socket.send((setting.ExportSetting()+"\n").encode())

        # Need to trigger dependencies so they are completed before the
        # initialized message.  Otherwise they can make it look like the
        # user made a change (enabling the save flag in the caller)
        # when it was really part of the initialization.
        self.CheckDependency()

        if EcceGlobals.PortOut != 0:
          if EcceGlobals.RestoreFlag == "NO_GUIValues":
            EcceGlobals.BatchValues.append("#INITIALIZED\n")
          else:
            EcceGlobals.Socket.send("#INITIALIZED\n".encode())
            # The dialog now shows a value the calculation does not hold.
            # Values sent before #INITIALIZED do not mark the calc modified,
            # so without this Launch reuses the old deck, and typing the
            # value already shown changes nothing.  Send them again as edits.
            for setting in notRestored:
                EcceGlobals.Socket.send(
                    (setting.ExportSetting()+"\n").encode())

        if EcceGlobals.RestoreFlag == "NO_GUIValues":
            # Send the batched list of values over the socket
            EcceGlobals.Socket.send(''.join(EcceGlobals.BatchValues).encode())
            self.OnClose(None)
        else:
            EcceGlobals.EventLoopStarted = True
            self.CheckButtonEnables()
            self.SetAutoLayout(True)
            self.Fit()
            


class EcceCheckBox(wx.CheckBox):
    """Ecce styled wxCheckBox."""

    def __init__(self, parent, label="", id=-1, pos=wx.DefaultPosition,
                 size=wx.DefaultSize, style=0, validator=wx.DefaultValidator,
                 name="checkBox", default=True, export=0, tip=""):
        wx.CheckBox.__init__(self, parent, id, label, pos, size,
                             style, validator, name)
        self.parent = parent

        if tip:
            self.SetToolTip(wx.ToolTip(tip))

        self.Bind(wx.EVT_CHECKBOX, self.OnChanges)

        self.save = self.default = default
        self.SetValue(default)
        self.parent.Settings.append(self)
        self.export = export


    def GetDefault():
        return self.default


    def SetDefault(default):
        self.default = default


    def GetExport():
        return self.export


    def SetExport(export):
        self.export = export

        
    def Reset(self):
        if self.NotDefault:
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
        self.parent.OnChanges(event)
        if EcceGlobals.AutoNavigation:
            if self.parent.FindFocus():
                self.parent.FindFocus().Navigate()


    def ExportSetting(self):
        needExport = self.export
        if (self.NotDefault()):
            needExport = 1
        return self.GetName() + "|" + str(int(self.GetValue())) + "||" + \
               str(int(self.IsEnabled())) + "|" + str(needExport) + \
               "|toggle_input"



class EcceFloatInput(wx.BoxSizer):
    """Ecce styled wxTextControl with a label that takes float values."""

    def __init__(self, parent, value="", id=-1, pos=wx.DefaultPosition,
                 size=(80, -1), style=wx.TE_PROCESS_ENTER,
                 validator=wx.DefaultValidator,
                 name="floatInput", default=0.0, label="", unit="",
                 softRange="", hardRange="", export=0, tip=""):
        wx.BoxSizer.__init__(self, wx.HORIZONTAL)
        self.text = wx.TextCtrl(parent, id, value, pos, size, style,
                                validator, name)
        self.parent = parent

        if tip:
            self.text.SetToolTip(wx.ToolTip(tip))

        self.SetBackgroundColour(EcceGlobals.InputColour)
        self.SetValue(str(default))
        self.save = self.default = default

        self.isInvalid = False
        self.softRange = softRange
        self.hardRange = hardRange
        self.label=0
        self.export = export
        if label:
            self.label = wx.StaticText(parent, -1, label+"   ")
            wx.BoxSizer.Add(self, self.label, 0, EcceGlobals.FlagDefault, 0)
        wx.BoxSizer.Add(self, self.text, 0, EcceGlobals.FlagDefault, 0)

        self.unitString = unit
        self.rangeString = ""
        if self.softRange:
            self.rangeString = self.softRange
        elif self.hardRange:
            self.rangeString = self.hardRange

        self.unitRange = 0
        if self.unitString or self.rangeString:
            self.unitRange = wx.StaticText(parent, -1, "  "+shownUnit(self.unitString)
                                           + "\n   " + self.rangeString)
            self.unitRange.SetFont(EcceGlobals.ScriptFontDefault)
            wx.BoxSizer.Add(self, self.unitRange, 0, EcceGlobals.FlagDefault, 0)

        self.parent.Settings.append(self)

        self.timer = wx.Timer(self.text)
        self.text.Bind(wx.EVT_CHAR, self.OnChar)
        self.text.Bind(wx.EVT_KILL_FOCUS, self.OnKillFocus)
        self.text.Bind(wx.EVT_TIMER, self.OnTimer)
        self.text.Bind(wx.EVT_ENTER_WINDOW, self.OnMouseEnter)
        self.text.Bind(wx.EVT_LEAVE_WINDOW, self.OnMouseLeave)


    def Reset(self):
        if self.NotDefault:
            self.SetValue(self.default)
            e = wx.CommandEvent()
            e.SetEventObject(self)
            self.parent.OnChanges(e)
            self.isInvalid = False
        

    def Save(self):
        try:
            value = float(self.GetValue())
            self.save = value
        except ValueError:
            if EcceGlobals.EnableDebug:
                print("ValueError in Save")


    def NotDefault(self):
        try:
            value = float(self.GetValue())
            return self.default != value
        except ValueError:
            if EcceGlobals.EnableDebug:
                print("ValueError in Function NotDefault")
            return True


    def NotSaved(self):
        try:
            value = float(self.GetValue())
            return self.save != value
        except ValueError:
            if EcceGlobals.EnableDebug:
                print("ValueError in Function NotSaved")
            return False


    def Enable(self, enable=True):
        if self.label:
            self.label.Enable(enable)
        if self.unitRange:
            self.unitRange.Enable(enable)
        if self.text.Enable(enable):
          # was not in the state specified (i.e. work was done)
          e = wx.CommandEvent()
          e.SetEventObject(self)
          self.parent.OnChanges(e)
        if enable:
            self.SetBackgroundColour(EcceGlobals.InputColour)
        else:
            self.SetBackgroundColour(EcceGlobals.ReadonlyColour)
        

    def FloatOnly(self, key):
        return (key < wx.WXK_SPACE 
                or key == wx.WXK_DELETE 
                or key > 255 
                or chr(key).isdigit() 
                or chr(key) in "Ee" 
                and "E" not in self.GetValue() 
                and "e" not in self.GetValue() 
                or chr(key) == "." 
                and "." not in self.GetValue() 
                or chr(key) in "+-" 
                and (self.GetValue() == "" 
                     or self.GetValue().endswith("e") 
                     or self.GetValue().endswith("E") 
                     or self.text.GetInsertionPoint() == 0))


    def FloatTest(self):
        try:
            value = float(self.GetValue())
            self.SetValue(str(value))
            self.parent.CheckButtonEnables()
            if not InRange(self.hardRange, value):
                self.parent.SetStatusText("Error: Value outside allowed range--"
                                          "must be " + EcceGlobals.Message,
                                          EcceGlobals.ERROR)
                self.SetValue(str(self.save))
                self.isInvalid = True
                self.SetFocus()
            elif not InRange(self.softRange, value):
                self.parent.SetStatusText("Warning: Value outside recommended "
                                          "range--typically " + 
                                          EcceGlobals.Message,
                                          EcceGlobals.WARNING)
                self.isInvalid = False
            else:
                self.isInvalid = False
        except ValueError:
            self.parent.SetStatusText("Error: %s is not a valid floating point "
                                      "number!" % self.GetValue(),
                                      EcceGlobals.ERROR)
            self.SetValue(str(self.save))
            self.isInvalid = True
            self.SetFocus()
        except OverflowError:
            self.parent.SetStatusText("Error: Input is out of range",
                                      EcceGlobals.ERROR)
            self.SetValue(str(self.save))
            self.isInvalid = True
            self.SetFocus()
        return self.isInvalid == False and value != self.save


    def OnChar(self, event):
        key = event.GetKeyCode()
        if (self.FloatOnly(key)):
            if EcceGlobals.TimerValidation:
                self.timer.Start(EcceGlobals.TimerLength, True)
            event.Skip()


    def OnKillFocus(self, event):
        self.timer.Stop()
        if (self.FloatTest()):
            self.OnChanges(event)
        event.Skip()


    def OnMouseEnter(self, event):
        self.timer.Stop()
        self.text.SetEditable(True)
        self.SetFocus()
        event.Skip()


    def OnMouseLeave(self, event):
        if EcceGlobals.TimerValidation:
            self.timer.Start(EcceGlobals.TimerLength, True)
        else:
            self.OnKillFocus(event)
        event.Skip()


    def OnTimer(self, event):
        if (self.FloatTest()):
            self.OnChanges(event)
        event.Skip()


    def OnChanges(self, event):
        event.SetEventObject(self)
        self.parent.OnChanges(event)
        if EcceGlobals.AutoNavigation:
            if self.parent.FindFocus():
                self.parent.FindFocus().Navigate()
        else:
            self.text.SetEditable(False)


    def GetValue(self):
        return self.text.GetValue()
    

    def SetValue(self, val):
        return self.text.SetValue(str(val))


    def GetDefault():
        return self.default


    def SetDefault(default):
        self.default = default
        

    def GetExport():
        return self.export


    def SetExport(export):
        self.export = export


    def GetLabel():
        if self.label:
            return self.label.GetLabel()
        else:
            return ""


    def SetLabel(label):
        if label:
            if self.label:
                self.label.SetLabel(label)
            else:
                self.label = wx.StaticText(self.parent, -1, label+"   ")
                wx.BoxSizer.Insert(self, 0, self.label, 0, EcceGlobals.FlagDefault, 0)
        else:
            if self.label:
                wx.BoxSizer.Remove(self, 0)
                self.label = 0


    def GetName(self):
        return self.text.GetName()


    def SetBackgroundColour(self, color):
        self.text.SetBackgroundColour(color)


    def SetFocus(self):
        self.text.SetSelection(0, self.text.GetLastPosition())
        self.text.SetFocus()
        self.text.SetSelection(0, self.text.GetLastPosition())


    def SetUnit(self, unit):
        self.unitString = unit
        if self.unitString or self.rangeString:
            self.unitRange.SetLabel("  " + shownUnit(self.unitString) + "\n   " +
                                    self.rangeString)


    def ExportSetting(self):
        needExport = self.export
        if (self.NotDefault()):
            needExport = 1
        return self.text.GetName() + "|" + str(self.text.GetValue()) + "|" + \
               self.unitString + "|" + str(int(self.text.IsEnabled())) + "|" +\
               str(needExport) + "|float_input"


class EcceExpInput(EcceFloatInput):
    def FloatTest(self):
        if not EcceFloatInput.FloatTest(self):
            return False
        value = float(self.GetValue())
        try:
            power = math.log10(value)
            if power == int(power):
                return True
            self.parent.SetStatusText("Error: Require a number that is exactly power of 10",
                                      EcceGlobals.ERROR)
        except OverflowError:
            self.parent.SetStatusText("Error: Input is out of range",
                                      EcceGlobals.ERROR)
        self.SetValue(str(self.save))
        self.isInvalid = True
        self.SetFocus()
        return False



class EcceComboBox(wx.BoxSizer):
    """Ecce style wxComboBox."""

    def __init__(self, parent, id=-1, pos=wx.DefaultPosition,
                 size=wx.DefaultSize, choices=[], style=0,
                 validator=wx.DefaultValidator, name = "choiceBox", default=0, 
                 label="", export=0, tip=""):
        wx.BoxSizer.__init__(self, wx.HORIZONTAL)
        self.parent = parent
        self.combo = wx.Choice(parent, id, pos, size, choices,
                               style, validator, name)

        if tip:
            self.combo.SetToolTip(wx.ToolTip(tip))
        self.SetBackgroundColour(EcceGlobals.InputColour)
#        self.combo.SetSize((5*max(map(len, choices))+40, -1))

        self.SetSelection(default)
        self.save = self.default = default
        self.label = 0
        self.export = export
        if label:
            self.label = wx.StaticText(parent, -1, label+"   ")
            wx.BoxSizer.Add(self, self.label, 0, EcceGlobals.FlagDefault, 0)
        wx.BoxSizer.Add(self, self.combo, 0, EcceGlobals.FlagDefault, 0)
        self.parent.Settings.append(self)
        
        self.combo.Bind(wx.EVT_CHOICE, self.OnChanges)


    def OnChanges(self, event):
        event.SetEventObject(self)
        self.parent.OnChanges(event)
        if EcceGlobals.AutoNavigation:
            if self.parent.FindFocus():
                self.parent.FindFocus().Navigate()


    def Reset(self):
        if self.NotDefault:
            self.SetSelection(self.default)
            e = wx.CommandEvent()
            e.SetEventObject(self)
            self.parent.OnChanges(e)
        

    def Save(self):
        self.save = self.GetSelection()


    def NotDefault(self):
        return self.default != self.GetSelection()


    def NotSaved(self):
        return self.save != self.GetSelection()


    def Enable(self, enable=True):
        if self.label:
            self.label.Enable(enable)
        if self.combo.Enable(enable):
          # was not in the state specified (i.e. work was done)
          e = wx.CommandEvent()
          e.SetEventObject(self)
          self.parent.OnChanges(e)
        if enable:
            self.SetBackgroundColour(EcceGlobals.InputColour)
        else:
            self.SetBackgroundColour(EcceGlobals.ReadonlyColour)


    def GetSelection(self):
        return self.combo.GetSelection()


    def SetSelection(self, sel):
        self.combo.SetSelection(sel)


    def GetValue(self):
        return self.combo.GetStringSelection()


    def SetValue(self, val):
        self.combo.SetStringSelection(val)


    def GetDefault():
        return self.default


    def SetDefault(default):
        self.default = default
        

    def GetExport():
        return self.export


    def SetExport(export):
        self.export = export


    def GetLabel():
        if self.label:
            return self.label.GetLabel()
        else:
            return ""


    def SetLabel(label):
        if label:
            if self.label:
                self.label.SetLabel(label)
            else:
                self.label = wx.StaticText(self.parent, -1, label+"   ")
                wx.BoxSizer.Insert(self, 0, self.label, 0, EcceGlobals.FlagDefault, 0)
        else:
            if self.label:
                wx.BoxSizer.Remove(self, 0)
                self.label = 0


    def GetName(self):
        return self.combo.GetName()


    def SetBackgroundColour(self, color):
        self.combo.SetBackgroundColour(color)


    def SetFocus(self):
        self.combo.SetFocus()


    def ExportSetting(self):
        needExport = self.export
        if (self.NotDefault()):
            needExport = 1
        return self.combo.GetName() + "|" + \
               str(self.combo.GetStringSelection()) + "||" +\
               str(int(self.combo.IsEnabled())) + "|" +  str(needExport) + \
               "|menu_input"



class EcceSpinCtrl(wx.BoxSizer):
    """Ecce style wxSpinControl with a label."""

    def __init__(self, parent, value="", id=-1, pos=wx.DefaultPosition,
                 size=(80, -1), style=wx.SP_ARROW_KEYS, unit = "",
                 initial=0, name="spinCtrl", default=0, label = "",
                 softRange="", hardRange="", export=0, tip=""):
        wx.BoxSizer.__init__(self, wx.HORIZONTAL)

        #Using SetRange was causing the control to take focus at startup
        self.softRange = softRange
        self.hardRange = hardRange
        lower, upper = GetRangeBounds(self.hardRange)
        if lower == None: lower = EcceGlobals.MinIntDefault
        if upper == None: upper = EcceGlobals.MaxIntDefault

        #now initialize the base class
        self.spin=wx.SpinCtrl(parent, id, value, pos, size, style,
                              lower, upper, initial, name)
        # GTK3 draws a spin control's - and + buttons beside the number; at a
        # fixed 80 px the + was cut off. Wide enough for its longest value.
        try:
            need = self.spin.GetSizeFromTextSize(self.spin.GetTextExtent("-88888").x).x
            if self.spin.GetSize().x < need:
                self.spin.SetMinSize((need, -1))
                self.spin.SetSize((need, -1))
        except Exception:
            pass
        self.parent = parent

        if tip:
            self.spin.SetToolTip(wx.ToolTip(tip))

        self.SetBackgroundColour(EcceGlobals.InputColour)
        self.SetValue(default)
        self.save = self.default = default

        self.isInvalid = False
        self.label = 0
        self.export = export
        if label:
            self.label = wx.StaticText(parent, -1, label+"   ")
            wx.BoxSizer.Add(self, self.label, 0, EcceGlobals.FlagDefault, 0)
        wx.BoxSizer.Add(self, self.spin, 0, EcceGlobals.FlagDefault, 0)
        self.unitString = unit
        self.rangeString = ""
        if self.softRange:
            self.rangeString = self.softRange
        elif self.hardRange:
            self.rangeString = self.hardRange
        self.unitRange = 0
        if self.unitString or self.rangeString:
            self.unitRange = wx.StaticText(parent, -1, "  "+shownUnit(self.unitString)
                                           + "\n   " + self.rangeString)
            self.unitRange.SetFont(EcceGlobals.ScriptFontDefault)
            wx.BoxSizer.Add(self, self.unitRange, 0, EcceGlobals.FlagDefault, 0)
        self.parent.Settings.append(self)

        self.timer = wx.Timer(self.spin)
        self.spin.Bind(wx.EVT_CHAR, self.OnChar)
        self.spin.Bind(wx.EVT_KILL_FOCUS, self.OnKillFocus)
        self.spin.Bind(wx.EVT_TIMER, self.OnTimer)
        self.spin.Bind(wx.EVT_ENTER_WINDOW, self.OnMouseEnter)
        self.spin.Bind(wx.EVT_LEAVE_WINDOW, self.OnMouseLeave)
        self.spin.Bind(wx.EVT_SPINCTRL, self.OnSpin)


    def IntTest(self):
        value = self.GetValue()
        if not InRange(self.softRange, value):
            self.parent.SetStatusText("Warning: Value outside recommended "
                                      "range " + self.softRange + "!", 
                                      EcceGlobals.WARNING)
            self.isInvalid = False
        else:
            self.isInvalid = False
        return self.isInvalid == False and value != self.save


    def OnChar(self, event):
        if EcceGlobals.TimerValidation:
            self.timer.Start(EcceGlobals.TimerLength, True)
        event.Skip()


    def OnKillFocus(self, event):
        self.timer.Stop()
        if self.IntTest():
            self.OnChanges(event)
        event.Skip()


    def OnMouseEnter(self, event):
        self.timer.Stop()
        self.SetFocus()
        event.Skip()


    def OnMouseLeave(self, event):
        if EcceGlobals.TimerValidation:
            self.timer.Start(EcceGlobals.TimerLength, True)
        else:
            self.OnKillFocus(event)
        event.Skip()
        

    def OnTimer(self, event):
        if self.IntTest():
            self.OnChanges(event)
        event.Skip()


    def OnSpin(self, event):
        if EcceGlobals.TimerValidation:
            self.timer.Start(EcceGlobals.TimerLength, True)
        event.Skip()


    def OnChanges(self, event):
        event.SetEventObject(self)
        self.parent.OnChanges(event)
        if EcceGlobals.AutoNavigation:
            if self.parent.FindFocus():
                self.parent.FindFocus().Navigate()
        event.Skip()


    def Reset(self):
        if self.NotDefault:
            self.SetValue(self.default)
            e = wx.CommandEvent()
            e.SetEventObject(self)
            self.parent.OnChanges(e)
            self.isInvalid = False
        

    def Save(self):
        self.save = self.GetValue()


    def NotDefault(self):
        return self.default != self.GetValue()


    def NotSaved(self):
        return self.save != self.GetValue()


    def Enable(self, enable=True):
        if self.label:
            self.label.Enable(enable)
        if self.unitRange:
            self.unitRange.Enable(enable)
        if self.spin.Enable(enable):
          # was not in the state specified (i.e. work was done)
          e = wx.CommandEvent()
          e.SetEventObject(self)
          self.parent.OnChanges(e)
        if enable:
            self.SetBackgroundColour(EcceGlobals.InputColour)
        else:
            self.SetBackgroundColour(EcceGlobals.ReadonlyColour)


    def SetFocus(self):
        self.spin.SetSelection(0, len(str(self.spin.GetValue())))
        self.spin.SetFocus()


    def GetValue(self):
        return self.spin.GetValue()


    def SetValue(self, val):
        self.spin.SetValue(val)


    def GetDefault():
        return self.default


    def SetDefault(default):
        self.default = default
        

    def GetExport():
        return self.export


    def SetExport(export):
        self.export = export


    def GetLabel():
        if self.label:
            return self.label.GetLabel()
        else:
            return ""


    def SetLabel(label):
        if label:
            if self.label:
                self.label.SetLabel(label)
            else:
                self.label = wx.StaticText(self.parent, -1, label+"   ")
                wx.BoxSizer.Insert(self, 0, self.label, 0, EcceGlobals.FlagDefault, 0)
        else:
            if self.label:
                wx.BoxSizer.Remove(self, 0)
                self.label = 0


    def GetName(self):
        return self.spin.GetName()


    def SetBackgroundColour(self, color):
        self.spin.SetBackgroundColour(color)


    def SetUnit(self, unit):
        self.unitString = unit
        if self.unitString or self.rangeString:
            self.unitRange.SetLabel("  " + shownUnit(self.unitString) + "\n   " + 
                                    self.rangeString)


    def ExportSetting(self):
        needExport = self.export
        if (self.NotDefault()):
            needExport = 1
        return self.spin.GetName() + "|" + str(self.spin.GetValue()) + "|" + \
               self.unitString + "|" + str(int(self.spin.IsEnabled())) + \
               "|" + str(needExport) + "|integer_input"



class EcceTabPanel(wx.Panel):
    """Ecce style panel with tabbed navigation."""

    def __init__(self, parent, rootPanel=0, column=2):
        wx.Panel.__init__(self, parent, -1, style = wx.TAB_TRAVERSAL)
        if not rootPanel:
            rootPanel = parent.GetParent()
        self.panelSizer = wx.FlexGridSizer(0, column, EcceGlobals.BorderDefault,
                                           EcceGlobals.BorderDefault)
        self.SetSizer(self.panelSizer)
        self.SetFont(EcceGlobals.FontDefault)
        self.Settings = rootPanel.Settings
        self.CheckButtonEnables = rootPanel.CheckButtonEnables
        self.OnChanges = rootPanel.OnChanges
        self.SetStatusText = rootPanel.SetStatusText


    def AddWidget(self, widget, flag=EcceGlobals.FlagDefault,
                  border=EcceGlobals.BorderDefault):
        self.panelSizer.Add(widget, 0, flag, border)
        self.Fit()


    def AddSpace(self):
        self.panelSizer.Add((0, 0), 0, EcceGlobals.FlagDefault,
                            EcceGlobals.BorderDefault)



class EcceTextInput(wx.BoxSizer):
    """Ecce style text input with label."""

    def __init__(self, parent, id=-1, pos=wx.DefaultPosition,
                 size=(80, -1), style=wx.TE_PROCESS_ENTER, 
                 validator = wx.DefaultValidator, name="textInput", default="", 
                 label="", export=0, tip=""):
        wx.BoxSizer.__init__(self, wx.HORIZONTAL)
        self.text = wx.TextCtrl(parent, id, default, pos, size, style,
                                validator, name)
        self.parent = parent

        if tip:
            self.text.SetToolTip(wx.ToolTip(tip))

        self.SetBackgroundColour(EcceGlobals.InputColour)
        self.save = self.default = default

        self.isInvalid = False
        self.label=0
        self.export = export
        if label:
            self.label = wx.StaticText(parent, -1, label+"   ")
            wx.BoxSizer.Add(self, self.label, 0, EcceGlobals.FlagDefault, 0)
        wx.BoxSizer.Add(self, self.text, 0, EcceGlobals.FlagDefault, 0)

        self.parent.Settings.append(self)

        self.timer = wx.Timer(self.text)
        self.text.Bind(wx.EVT_CHAR, self.OnChar)
        self.text.Bind(wx.EVT_KILL_FOCUS, self.OnKillFocus)
        self.text.Bind(wx.EVT_TIMER, self.OnTimer)
        self.text.Bind(wx.EVT_ENTER_WINDOW, self.OnMouseEnter)
        self.text.Bind(wx.EVT_LEAVE_WINDOW, self.OnMouseLeave)


    def OnChar(self, event):
        if EcceGlobals.TimerValidation:
            self.timer.Start(EcceGlobals.TimerLength, True)
        event.Skip()


    def OnKillFocus(self, event):
        self.timer.Stop()
        self.OnChanges(event)
        event.Skip()


    def OnMouseEnter(self, event):
        self.timer.Stop()
        self.SetFocus()
        event.Skip()


    def OnMouseLeave(self, event):
        if EcceGlobals.TimerValidation:
            self.timer.Start(EcceGlobals.TimerLength, True)
        else:
            self.OnKillFocus(event)
        event.Skip()


    def OnTimer(self, event):
        self.OnChanges(event)
        event.Skip()


    def OnChanges(self, event):
        event.SetEventObject(self)
        self.parent.OnChanges(event)
        if EcceGlobals.AutoNavigation:
            if self.parent.FindFocus():
                self.parent.FindFocus().Navigate()

        
    def Reset(self):
        if self.NotDefault:
            self.SetValue(self.default)
            e = wx.CommandEvent()
            e.SetEventObject(self)
            self.parent.OnChanges(e)
            self.SetBackgroundColour(EcceGlobals.InputColour)
        

    def Save(self):
        self.save = self.GetValue()


    def NotDefault(self):
        return self.default != self.GetValue()


    def NotSaved(self):
        return self.save != self.GetValue()


    def Enable(self, enable=True):
        if self.label:
            self.label.Enable(enable)
        if self.text.Enable(enable):
          # was not in the state specified (i.e. work was done)
          e = wx.CommandEvent()
          e.SetEventObject(self)
          self.parent.OnChanges(e)
        if enable:
            self.SetBackgroundColour(EcceGlobals.InputColour)
        else:
            self.SetBackgroundColour(EcceGlobals.ReadonlyColour)
        

    def GetValue(self):
        return self.text.GetValue()
    

    def SetValue(self, val):
        return self.text.SetValue(val)


    def GetDefault():
        return self.default


    def SetDefault(default):
        self.default = default
        

    def GetExport():
        return self.export


    def SetExport(export):
        self.export = export


    def GetLabel():
        if self.label:
            return self.label.GetLabel()
        else:
            return ""


    def SetLabel(label):
        if label:
            if self.label:
                self.label.SetLabel(label)
            else:
                self.label = wx.StaticText(self.parent, -1, label+"   ")
                wx.BoxSizer.Insert(self, 0, self.label, 0, EcceGlobals.FlagDefault, 0)
        else:
            if self.label:
                wx.BoxSizer.Remove(self, 0)
                self.label = 0


    def GetName(self):
        return self.text.GetName()


    def SetBackgroundColour(self, color):
        self.text.SetBackgroundColour(color)


    def SetFocus(self):
        self.text.SetFocus()


    def ExportSetting(self):
        needExport = self.export
        if (self.NotDefault()):
            needExport = 1
        return self.text.GetName() + "|" + self.text.GetValue() + "||" + \
               str(int(self.text.IsEnabled())) + "|" + str(needExport) + \
               "|text_input"

