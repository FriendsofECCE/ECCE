
#include <iostream>
#include "util/MqttLink.H"
#include "wx/timer.h"

#include "util/EcceURL.H"

#include "tdat/AuthCache.H"

#include "dsm/EDSIFactory.H"
#include "dsm/EDSIServerCentral.H"
#include "dsm/ResourceDescriptor.H"

#include "wxgui/ewxWindowUtils.H"
#include "CalcEdApp.H"
#include "CalcEdMessages.H"
#include "CalcEd.H"

IMPLEMENT_APP(CalcEdApp)


CalcEdApp::CalcEdApp()
  : ewxApp(),
    p_calced(NULL),
    p_msgs(NULL)
{

}


CalcEdApp::~CalcEdApp()
{

}


bool CalcEdApp::OnInit()
{
  // A program of its own never runs in one-process mode: only the
  // Organizer takes ECCE_ONE_PROCESS (#983).
  MqttLink::takeOneProcessSwitch(false);
  ewxApp::OnInit();

  bool started = false;   // by the gateway, which sends ecce_invoke
  if (argc>2 && strcmp(argv[1].ToStdString().c_str(),"-pipe")==0) {
    AuthCache::getCache().pipeIn(argv[2].ToStdString());
    started = true;
  }

  p_calced = new CalcEd(NULL);
  p_msgs = new CalcEdMessages(p_calced);
  p_calced->setMessages(p_msgs);

  string context("");

  //  "-context URL" may follow "-pipe FILE" (tests/apps/qe_walkthrough_test.py).
  for (int a = 1; a + 1 < this->argc; a++) {
    if (strcmp(this->argv[a].ToStdString().c_str(), "-context") == 0) {
      context = this->argv[a + 1];
      break;
    }
  }

  SetTopWindow(p_calced);
  if (!context.empty()) {
    p_calced->setContext(context);
  }
  if (!context.empty() || !started) {
    //  Without -pipe no ecce_invoke follows.
    p_msgs->showEditor();
    if (getenv("ECCE_DIAG"))
      std::cerr << "CALCED: shown at start" << std::endl;
  } else {
    //  Started by the gateway, the calculation arrives in ecce_invoke after
    //  notifyReady(); shown before it, the empty editor is resized to the
    //  filled one's size on screen.  The timer covers an invoke that is lost.
    wxTimer *timer = new wxTimer();   // lives until the process exits
    CalcEdMessages *msgs = p_msgs;
    timer->Bind(wxEVT_TIMER, [msgs](wxTimerEvent&) {
      if (msgs->shown()) return;
      msgs->showEditor();
      if (getenv("ECCE_DIAG"))
        std::cerr << "CALCED: shown without an invoke" << std::endl;
    });
    timer->StartOnce(5000);
  }

  //  Subscribe to Messages
  p_msgs->subscribeMessages();
  p_msgs->startSubscriber();
  p_msgs->notifyReady();

  return true;
}


int CalcEdApp::OnExit()
{
  //  The editor window owns its dispatcher and unsubscribes it.

  return 0;
}


string CalcEdApp::getName() const
{
  return CALCED;
}
