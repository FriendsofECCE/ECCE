/**
 * @file
 *
 *
 */
#include "util/LiveCount.H"
#include <iostream>
 using std::cout;
 using std::cerr;
 using std::endl;

#if defined(__GNUG__) && !defined(__APPLE__)
#pragma implementation "WxFeedback.H"
#endif

// For compilers that support precompilation, includes "wx/wx.h".
#include "wx/wxprec.h"

#ifdef __BORLANDC__
#pragma hdrstop
#endif

#ifndef WX_PRECOMP
#include "wx/wx.h"
#endif

#include "wx/bitmap.h"  // for wxNullBitmap
#include "wx/evtloop.h"

#include "util/Preferences.H"
#include "util/PreferenceLabels.H"
#include "util/JMSMessage.H"
#include "util/JMSPublisher.H"
#include "util/ResourceUtils.H"
#include "util/Color.H"

#include "dsm/ResourceDescriptor.H"
#include "dsm/PropertyTask.H"
#include "dsm/EDSIFactory.H"
#include "dsm/TaskJob.H"
#include "dsm/UmbrellaWindows.H"
#include "dsm/VDoc.H"

#include "wxgui/ewxWindowUtils.H"
#include "wxgui/ewxTextCtrl.H"
#include "wxgui/ewxMenu.H"
#include "wxgui/WxState.H"
#include "wxgui/WxFeedback.H"
#include "wxgui/ewxBitmap.H"
#include "wxgui/ewxMessageDialog.H"
#include "wxgui/ewxColor.H"
#include "wxgui/ewxThemeColours.H"


WxFeedback* WxFeedback::p_feedback = (WxFeedback*)0;

/**
 * Default Constructor.
 */
WxFeedback::WxFeedback( ) : WxFeedbackGUI()
{
   p_timer = 0;
   p_textMenu = 0;
   p_textEvtHandler = 0;
}


/**
 * Constructor.
 * Status is set to NA.
 *
 * Connect your application to Save by calling setSaveHandler and putting
 * the button from addSaveButton in its button row.
 */
WxFeedback::WxFeedback( wxWindow* parent, wxWindowID id,
                        const wxPoint& pos, const wxSize& size,
                        long style )
  : WxFeedbackGUI(parent, id, pos, size, style)
{
   p_saveHandler = 0;
   p_editStatus = NA;
   p_stateIcon = new WxState(p_statePanel);
   p_beepWarn = p_beepError = p_confirmResets = true;
   if (p_feedback == (WxFeedback*)0) {
     p_feedback = this;
   }
   readPreferences();

   // Save lives in the host's button row (addSaveButton); the icon button
   // here is only the read-only lock, a state and not an action.
   p_hostSave = 0;

   p_textMenu = new ewxMenu;
   p_textMenu->Append(wxID_CLEAR, "Clear", "", wxITEM_NORMAL);
   Connect(wxID_CLEAR,
           wxEVT_COMMAND_MENU_SELECTED,
           wxCommandEventHandler(WxFeedback::OnClearText));

   p_textMenu->AppendSeparator();
   p_textMenu->Append(wxID_HOME, "Show Gateway", "", wxITEM_NORMAL);
   Connect(wxID_HOME,
           wxEVT_COMMAND_MENU_SELECTED,
           wxCommandEventHandler(WxFeedback::OnShowGateway));

   p_textEvtHandler = new FeedbackTextEvtHandler();
   ewxTextCtrl *text = ((ewxTextCtrl*)FindWindow(ID_TEXTCTRL_FEEDBACK_MSG));
   if (text) {
#ifdef __WXOSX__
     // The fixed 60 px showed ~2 lines on macOS and cut the top one;
     // size the pane from the font so whole lines fit.
     int lineH = text->GetCharHeight();
     // A whole number of lines: the view scrolls to the end, and any
     // fraction of a line shows as a clipped line at the top.
     text->SetMinSize(wxSize(-1, wxMax(60, 5*lineH)));
     // WxFeedbackGUI::Create already froze this panel's min size from the
     // 60 px text, so the larger text min size never reached the frame.
     GetSizer()->Fit(this);
     GetSizer()->SetSizeHints(this);
#endif
     text->SetValidator(wxDefaultValidator);
     text->PushEventHandler(p_textEvtHandler);
   }

   p_timer = new wxTimer(this);
   Connect(wxID_ANY,
           wxEVT_TIMER,
           wxTimerEventHandler(WxFeedback::FlashOff));
}


/**
 * Destructor.
 */
WxFeedback::~WxFeedback()
{
  // A pending one-shot tick would otherwise be delivered to a freed handler.
  if (p_timer) {
    p_timer->Stop();
    delete p_timer;
  }
  delete p_textMenu;
  // wx does not delete pushed handlers when the window goes.
  wxWindow *text = FindWindow(ID_TEXTCTRL_FEEDBACK_MSG);
  if (text) text->RemoveEventHandler(p_textEvtHandler);
  delete p_textEvtHandler;
}

int WxFeedback::getSaveId() const
{
   return ID_SAVE;
}


void WxFeedback::FlashOn(const wxColour& bkg)
{
  ewxTextCtrl *text = ((ewxTextCtrl*)FindWindow(ID_TEXTCTRL_FEEDBACK_MSG));
  wxString saved = text->GetValue();
  text->Clear();
  text->SetBackgroundColour(bkg);
  text->SetValue(saved);

  p_timer->Start(500, wxTIMER_ONE_SHOT);
}


/**
 * Event handling function for timer.
 *
 * Restores the read-only background color for the ewxLogTextCtrl.
 */
void WxFeedback::FlashOff(wxTimerEvent& WXUNUSED(event))
{
  ewxTextCtrl *text = ((ewxTextCtrl*)FindWindow(ID_TEXTCTRL_FEEDBACK_MSG));
  wxString saved = text->GetValue();
  text->Clear();
  text->SetBackgroundColour(ewxStyledWindow::getReadonlyColor());
  text->SetValue(saved);
}


/**
 * Reload system preferences.
 * Example preferences include state color, and warning/error beep/flashing
 */
void WxFeedback::readPreferences()
{
   Preferences userPrefs(PrefLabels::GLOBALPREFFILE);
   userPrefs.getBool(PrefLabels::ERRORBEEP,p_beepError);
   userPrefs.getBool(PrefLabels::WARNINGBEEP,p_beepWarn);

   Preferences resetPrefs("Organizer");
   resetPrefs.getBool("Organizer.ConfirmResets", p_confirmResets);

   p_stateIcon->refresh();
}



/**
 * Sets up the save icon handler.
 * You must call this to get save events.  I was unable to force the events
 * to propagate with the custom widget we have.  The custom widget provides
 * style that we could not get with current version of wx/gtk
 */
void WxFeedback::setSaveHandler(FeedbackSaveHandler *handler)
{
   p_saveHandler = handler;
}

/**
 * Set the associated task in order to carry out the reset state operation
 */
void WxFeedback::setContextURL(const EcceURL& url)
{
  p_task = dynamic_cast<PropertyTask*>(EDSIFactory::getResource(url));
  if (p_task != 0) {
    FlatBitmapButton *reset = ((FlatBitmapButton*)
                                FindWindow(ID_RESETSTATE));
    reset->SetBitmap(ewxBitmap("calcreset.xpm", wxBITMAP_TYPE_XPM));
  }
}

/**
 * Shows the label in the context label area (between state and edit icons)
 */
void WxFeedback::setContextLabel(const string& label)
{
   ewxStaticText *text =
       ((ewxStaticText*)FindWindow(wxID_STATIC_FEEDBACK_CONTEXT));
   text->SetLabel(label.c_str());
   p_topLineSizer->Layout();
}


void WxFeedback::fillHeight()
{
   wxWindow *text = FindWindow(ID_TEXTCTRL_FEEDBACK_MSG);
   text->SetMaxSize(wxDefaultSize);
   wxSizer *row = text->GetContainingSizer();
   if (wxSizerItem *it = GetSizer()->GetItem(row))
      it->SetProportion(1);
   Layout();
}


int WxFeedback::unusedHeight() const
{
   wxWindow *text = FindWindow(ID_TEXTCTRL_FEEDBACK_MSG);
   return GetClientSize().y - (text->GetPosition().y + text->GetSize().y);
}


/**
 * Set the edit status.
 * This results in the appropriate icon being displayed except for
 * NA which displays no icon.
 *
 * There is no explicit connection between the runstate and the
 * editstate.
 */
void WxFeedback::setEditStatus(WxFeedback::EditStatus status)
{

   p_editStatus = status;

   FlatBitmapButton *save = (FlatBitmapButton*) FindWindow( getSaveId());

   if (p_hostSave) p_hostSave->Enable(status == MODIFIED);
   if (status == READONLY) {
      save->SetBitmap(ewxBitmap("lock.xpm",wxBITMAP_TYPE_XPM));
      save->Show(true);
      save->showBorder(false);
   } else {
      save->Show(false);
   }
   p_topLineSizer->Layout();
}


wxButton* WxFeedback::adoptSaveButton(wxWindow *parent)
{
   if (p_hostSave == 0) {
      p_hostSave = new wxButton(parent, wxID_ANY, _("Save"));
      p_hostSave->SetToolTip(_("Save changes (Ctrl+S)"));
      p_hostSave->Enable(p_editStatus == MODIFIED);
      p_hostSave->Bind(wxEVT_BUTTON, [this](wxCommandEvent& e) {
         onSaveClicked(e);
      });
   }
   return p_hostSave;
}


/**
 * Creates the Save button in the sizer "row", just before "anchor" (the
 * Launch button in the code editors) or at the end when there is none.
 */
void WxFeedback::addSaveButton(wxWindow *parent, wxSizer *row,
                               wxWindow *anchor)
{
   size_t pos = row->GetItemCount();
   if (anchor) {
      int idx = row->GetChildren().IndexOf(row->GetItem(anchor));
      if (idx != wxNOT_FOUND) pos = (size_t)idx;
   }
   row->Insert(pos, adoptSaveButton(parent), 0,
               wxALIGN_CENTER_VERTICAL|wxLEFT|wxRIGHT, 5);
}


/**
 * Get the edit status.
 */
WxFeedback::EditStatus WxFeedback::getEditStatus() const
{
   return p_editStatus;
}



/**
 * Add to the message area.  
 * @param message text to add
 * @param severity - @see WxFeedback::Severity
 * @param clear clears existing text first if true
 * @param flush immediately displays message by flushing event queue
 */
void WxFeedback::setMessage(const string& message, 
      const WxFeedback::Severity& severity,
      const bool& clear, const bool& flush)
{
   //  ECCE_FEEDBACK_STDERR: the message area on stderr too, for tests
   //  that drive a window through its script hook.
   if (getenv("ECCE_FEEDBACK_STDERR"))
      fprintf(stderr, "FEEDBACK: %s\n", message.c_str());
   //  A warning or error with nothing to say (an empty failure reason, a
   //  lone "?") only buries the earlier message under a bare label.
   if (severity != WxFeedback::INFO) {
      const size_t a = message.find_first_not_of(" \t\r\n\"'");
      const size_t b = message.find_last_not_of(" \t\r\n\"'");
      if (a == string::npos || (a == b && message[a] == '?'))
         return;
   }
   if (clear) {
      clearMessage();
   }
   ewxTextCtrl *text = ((ewxTextCtrl*)FindWindow(ID_TEXTCTRL_FEEDBACK_MSG));
   // SetValue doesn't work. operator<< sortof works
   //text->SetValue(message.c_str());
   // The separator goes before the next message, not after this one: a
   // trailing newline leaves a blank last row under the scrolled-to-end view.
   if (text->GetLastPosition() != 0) {
      (*text) << "\n";
   }

   if (severity == WxFeedback::ERROR) 
     (*text) << "ERROR: ";
   else if (severity == WxFeedback::WARNING) 
     (*text) << "WARNING: ";
   else if (severity == WxFeedback::SYSTEM) 
     (*text) << "SYSTEM: ";

   // Units and names are UTF-8 on every platform (Windows' char is not).
   wxString shown = wxString::FromUTF8(message.c_str());
   if (shown.empty()) shown = message.c_str();
   (*text) << shown;

   if ((p_beepWarn && (severity == WxFeedback::WARNING)) ||
       (p_beepError && (severity==ERROR || severity==SYSTEM))) {
      wxBell();
   }

   if (severity == WxFeedback::WARNING) {
      FlashOn(ewxThemeColours::statusTint(ewxThemeColours::UNSURE));
   } else if (severity==ERROR || severity==SYSTEM) {
      FlashOn(ewxThemeColours::statusTint(ewxThemeColours::BAD));
   }

   //  flush: draw the message now, for callers in synchronous work. Only
   //  UI events (paint, size) are processed; wxSafeYield would disable
   //  every top-level window, which greys the whole main window when the
   //  tools are tabs. Input waits in the queue instead of being dropped.
   if (flush) {
      text->Update();
      if (wxEventLoopBase *loop = wxEventLoopBase::GetActive())
         loop->YieldFor(wxEVT_CATEGORY_UI);
   }
}


/**
 * Clears the message area.
 */
void WxFeedback::clearMessage()
{
   ewxTextCtrl *text = ((ewxTextCtrl*)FindWindow(ID_TEXTCTRL_FEEDBACK_MSG));
   text->SetValue("");
}


/**
 * Sets the runstate.
 * The state icon will be redrawn to reflect the changed state.
 */
void WxFeedback::setRunState(ResourceDescriptor::RUNSTATE state)
{
   p_stateIcon->setRunState(state);

   FlatBitmapButton *reset = ((FlatBitmapButton*)
                               FindWindow(ID_RESETSTATE));
   if (state == ResourceDescriptor::STATE_COMPLETED ||
       state == ResourceDescriptor::STATE_KILLED ||
       state == ResourceDescriptor::STATE_UNSUCCESSFUL ||
       state == ResourceDescriptor::STATE_FAILED ||
       state == ResourceDescriptor::STATE_SYSTEM_FAILURE) {
     // show the reset state button
    reset->Show();
   } else {
     // hide the reset state button
    reset->Hide();
   }
   p_topLineSizer->Layout();
}


ResourceDescriptor::RUNSTATE WxFeedback::getRunState() const
{
   return p_stateIcon->getRunState();
}


/**
 * Hides the entire top line sizer recursively.
 */
void WxFeedback::hideTopLine()
{
  bool show = false;
  bool recursive = true;
  GetSizer()->Show(p_topLineSizer, show, recursive);
}

/**
 * Shows the entire top line sizer recursively.
 */
void WxFeedback::showTopLine()
{
  bool show = true;
  bool recursive = true;
  GetSizer()->Show(p_topLineSizer, show, recursive);
}


/**
 * Hides run state icon for apps that don't use it.
 */
void WxFeedback::hideStateIcon()
{
   p_stateIcon->Hide();
}


/**
 * Hides EditState icon for apps that don't use it.
 */
void WxFeedback::hideEditState()
{
   FlatBitmapButton *save = (FlatBitmapButton*) FindWindow( getSaveId());
   save->Hide();
}


void WxFeedback::resetForRerun()
{
  bool doit = true;

  if (p_confirmResets) {
    string msg = "Resetting to rerun this task will remove all existing"
                 " output data from the previous run.  Continue?";
    const string kept = UmbrellaWindows::keptByReset(dynamic_cast<TaskJob*>(p_task));
    if (!kept.empty())
      msg = "Resetting to rerun this task makes it ready to launch again.  " + kept +
            "  Continue?";

    ewxMessageDialog msgDlg(ewxWindowUtils::getTopWindow(this), msg,
                            "Reset Task?",
                            wxOK|wxCANCEL|wxICON_QUESTION,
                            wxDefaultPosition);
    if (msgDlg.ShowModal() == wxID_CANCEL) {
      doit = false;
    }
  }

  if (doit) {
    string kept;
    if (UmbrellaWindows::resetKeeping(dynamic_cast<TaskJob*>(p_task), 0, &kept)) {
      if (!kept.empty()) setMessage(kept);
    } else
      p_task->resetForRerun(ResourceDescriptor::STATE_READY);
  }
}


/**
 * Handle reset state clicked
 */
void WxFeedback::onResetstateClicked( wxCommandEvent& event )
{
  resetForRerun();
  event.Skip();
}


/**
 * Handle save button clicked
 */
void WxFeedback::onSaveClicked( wxCommandEvent& event )
{
  if (p_saveHandler!=0 && p_editStatus==MODIFIED)
    p_saveHandler->processSave();
  event.Skip();
}


void WxFeedback::OnContextMenu( wxContextMenuEvent& event )
{
  wxPoint pt = event.GetPosition();

  if (event.GetClientObject()) { // Right click event inside text area
    if ( pt.x == -1 && pt.y == -1 ) { //(this is how MSW indicates it)
      pt = wxPoint(20, 20);
    }
    else {                // event was generated by mouse, use supplied coords
      pt = ScreenToClient(pt);
    }
    ewxPopupMenu(this, *p_textMenu, pt);
  }
  else  // Right click event outside text area
    ;
}


void WxFeedback::OnClearText(wxCommandEvent& event)
{
  ewxTextCtrl *text = ((ewxTextCtrl*)FindWindow(ID_TEXTCTRL_FEEDBACK_MSG));
  if (text) {
    text->Clear();
  }
}

void WxFeedback::OnShowGateway(wxCommandEvent& event)
{
  JMSPublisher publisher("Feedback");
  JMSMessage *msg = publisher.newMessage();
  publisher.publish("ecce_gateway_raise",*msg);
  delete msg;
}


/**
 * Return instance of WxFeedback widget, if it exists
 */
WxFeedback* WxFeedback::getFeedback(wxWindow *win)
{
  // Navigate to top of current window
  wxWindow *topWin = ewxWindowUtils::getTopWindow(win);

  // Recurse to see if there is a WxFeedback instance on this window
  WxFeedback *ret = findFeedback(topWin);

  // If none found, fallback to the static one that would be on
  // a different window in the same app
  if (ret == (WxFeedback*)0)
    ret = p_feedback;

  return ret;
}

WxFeedback* WxFeedback::findFeedback(wxWindow *win)
{
   WxFeedback *feedback = dynamic_cast<WxFeedback*>(win);
   if (feedback != (WxFeedback*)0) {
      return feedback;
   }

   wxWindowList children = win->GetChildren();
   wxWindowList::compatibility_iterator node = children.GetFirst();

   while (feedback==(WxFeedback*)0 && node) {
      wxWindow *child = (wxWindow*)node->GetData();

      // Recursive call to navigate children
      feedback = findFeedback(child);

      node = node->GetNext();
   }

   return feedback;
}


FeedbackTextEvtHandler::FeedbackTextEvtHandler()
{
  LiveCount::add("FeedbackTextEvtHandler", 1);
  p_clientData = new wxClientData;
  Connect(wxEVT_CONTEXT_MENU,
          wxContextMenuEventHandler(FeedbackTextEvtHandler::OnContextMenu));
}


FeedbackTextEvtHandler::~FeedbackTextEvtHandler()
{
  LiveCount::add("FeedbackTextEvtHandler", -1);
  Disconnect(wxEVT_CONTEXT_MENU,
             wxContextMenuEventHandler(FeedbackTextEvtHandler::OnContextMenu));
  delete p_clientData;
  p_clientData = 0;
}


void FeedbackTextEvtHandler::OnContextMenu(wxContextMenuEvent & event)
{
  event.SetClientObject(p_clientData);
  event.Skip();
}
