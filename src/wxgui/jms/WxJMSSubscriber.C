/**
 * @file
 *
 * libmosquitto's thread receives the messages; each is handed to the GUI
 * thread with wxApp::CallAfter, so callbacks run exactly where the socket
 * event handler's did.
 */
#include <stdlib.h>
#include <unistd.h>

#include <algorithm>
#include <iostream>
#include <memory>
  using namespace std;

#include "util/Ecce.H"
#include "util/ErrMsg.H"
#include "util/JMSMessage.H"
#include "util/JMSPublisher.H"
#include "util/MqttLink.H"
#include "wxgui/WxJMSSubscriber.H"

#include "wx/wx.h"

// GUI thread only.
// Never freed: a subscriber may go after this file's statics.
static std::vector<WxJMSSubscriber*> &s_all = *new std::vector<WxJMSSubscriber*>;
static std::atomic<int> s_deferAll{0};   // the messaging thread reads it

/**
 * Constructor - need to supply name of app/tool in order
 * to be able to identify unique subscriber key
 */
WxJMSSubscriber::WxJMSSubscriber(const string& toolName) {
  s_all.push_back(this);
  p_toolName = toolName;
  p_started = false;
  p_messagingEnabled = (getenv("ECCE_NO_MESSAGING") == NULL) ? true : false;
  if (p_messagingEnabled) {
    // Every GUI program with messaging comes through here. A test run
    // reads stderr instead: a modal box would stall its scripted app.
    static bool handlerSet = false;
    if (!handlerSet && Ecce::guiAvailable() && !getenv("ECCE_TEST_HOME")) {
      handlerSet = true;
      MqttLink::setNoBrokerHandler([](const string& file) {
        if (!wxTheApp) return;
        wxTheApp->CallAfter([file]() {
          wxMessageBox("This program could not find the message broker of "
                       "its ECCE session (" + file + "), so it runs without "
                       "messaging: other ECCE windows will not hear from it, "
                       "and jobs it launches will not report back to it.\n\n"
                       "Save your work, then start ECCE again with 'ecce'.",
                       "ECCE: no message broker", wxOK | wxICON_WARNING);
        });
      });
    }
    p_ep = std::make_shared<MqttEndpoint>(toolName);
    p_ep->handler = [this](const string& t, JMSMessage& m) { deliver(t, m); };
    p_ep->arrival = [this](const string& t, JMSMessage& m) { messageArrived(t, m); };
    p_ep->poster = [](std::shared_ptr<MqttEndpoint> ep, MqttInbound in) {
      // The endpoint is held by the closure; process() drops the message if
      // the subscriber was unsubscribed meanwhile.
      if (wxTheApp)
        wxTheApp->CallAfter([ep, in]() { ep->process(in); });
    };
  }
}

/**
 * Destructor - Unsubscribes from JMS
 */
WxJMSSubscriber::~WxJMSSubscriber() {
  s_all.erase(std::remove(s_all.begin(), s_all.end(), this), s_all.end());
  unsubscribe();
}

/**
 * Unsubscribes and frees memory used by cb structures.
 */
void WxJMSSubscriber::unsubscribe() {
  if (!p_ep) return;

  for (wxCbMap::iterator it = cbStructs.begin(); it != cbStructs.end(); it++)
    delete (*it).second;
  cbStructs.clear();

  p_ep->kill();
  p_ep->clear();
  MqttLink::instance().deactivate(p_ep);
  p_ep.reset();
  p_started = false;
}

/**
 * Subscribes to every topic added so far.  An app should call this only
 * once, after all subscriptions have been subscribed to.
 */
bool WxJMSSubscriber::startSubscriber() {
  if (!p_ep) return false;
  p_started = true;
  MqttLink::instance().activate(p_ep);
  return true;
}

/**
 * Holds (and discards) all incoming messages for this
 * subscriber until notified otherwise.
 */
bool WxJMSSubscriber::holdMessages() {
  if (!p_ep) return false;
  p_ep->hold(true);
  return true;
}

/**
 * Resumes normal handling of incoming messages.
 */
void WxJMSSubscriber::answerAs(const string& alias, const string& topic)
{
  if (p_ep) p_ep->answerAs(alias, topic);
}


bool WxJMSSubscriber::resumeMessaging() {
  if (!p_ep) return false;
  p_ep->hold(false);
  return true;
}

void WxJMSSubscriber::deferMessages(bool on) {
  if (on) ++p_deferring;
  else if (p_deferring > 0) --p_deferring;
  if (!on) runDeferred();
}

bool WxJMSSubscriber::deferring() const {
  return p_deferring > 0 || s_deferAll > 0;
}

void WxJMSSubscriber::deferAll(bool on) {
  s_deferAll += on ? 1 : -1;
  if (s_deferAll > 0) return;
  for (WxJMSSubscriber *s : s_all) s->runDeferred();
}

void WxJMSSubscriber::runDeferred() {
  if (deferring() || p_deferred.empty()) return;
  auto waiting = std::make_shared<std::vector<std::pair<string, JMSMessage> > >();
  waiting->swap(p_deferred);
  // Queued on this handler, not on wxTheApp: wx drops the call with the
  // subscriber, which a tab closed right after its launch takes with it.
  CallAfter([this, waiting]() {
    for (auto& m : *waiting) deliver(m.first, m.second);
  });
}

/**
 * Records the callback; only one subscription per topic.
 */
bool WxJMSSubscriber::subscribeInternal(const char* topicStr,
                                        wxJMSCallbackStructure* cb,
                                        bool filterSelf) {
  bool ret = false;
  EE_ASSERT(cb, EE_FATAL, "cbStruct is NULL!");

  string topic(topicStr);
  if (cbStructs.find(topic) == cbStructs.end()) {
    cbStructs[topic] = cb;
    p_ep->add(topic, filterSelf);
    if (p_started) MqttLink::instance().activate(p_ep);
    ret = true;
  } else {
    EE_RT_ASSERT(false, EE_WARNING,
                 "Subscribe failed! You already subscribed to topic " + topic);
    delete cb;
  }
  return ret;
}

bool WxJMSSubscriber::subscribe(const char* topicStr,
                                WxJMSListener *l,
                                wxJmsCBFunc handler,
                                bool filterSelf) {
  bool ret = false;
  if (p_ep) {
    wxJMSCallbackStructure* cbStruct = new wxJMSCallbackStructure;
    cbStruct->funcPtr.classFunc = handler;
    cbStruct->classPtr = l;
    ret = subscribeInternal(topicStr, cbStruct, filterSelf);
  }
  return ret;
}

/**
 * For static callback functions.
 */
bool WxJMSSubscriber::subscribe(const char* topicStr,
                               wxJmsStaticCBFunc handler,
                               bool filterSelf) {
  bool ret = false;
  if (p_ep) {
    wxJMSCallbackStructure* cbStruct = new wxJMSCallbackStructure;
    cbStruct->funcPtr.staticFunc = handler;
    cbStruct->classPtr = NULL;
    ret = subscribeInternal(topicStr, cbStruct, filterSelf);
  }
  return ret;
}

/**
 * Use this to get your tool name, as used for message identification.
 */
string WxJMSSubscriber::getMyName() const {
  return p_toolName;
}

/**
 * The id this subscriber's messages are stamped and targeted with: the pid,
 * or one per tool instance in a shared process (MqttLink::newInstanceId).
 */
string WxJMSSubscriber::getMyID() const {
  return p_ep ? p_ep->id() : MqttLink::processId();
}

void WxJMSSubscriber::messageArrived(const string&, JMSMessage&) {}

/**
 * GUI thread: finds the callback for the topic and makes the call.
 */
void WxJMSSubscriber::deliver(const string& topic, JMSMessage& msg) {
  if (deferring()) {
    p_deferred.emplace_back(topic, msg);
    return;
  }
  wxCbMap::iterator it = cbStructs.find(topic);
  if (it == cbStructs.end()) return;
  // Test hook: which tool took which message from whom (#983).
  static const bool trace = getenv("ECCE_TEST_MESSAGES") != 0;
  if (trace)
    std::cerr << "ECCE_TEST_MESSAGES: " << getMyName() << " " << getMyID()
              << " pid=" << MqttLink::processId() << " " << topic << " from "
              << msg.getSender().getName() << " " << msg.getSender().getID()
              << std::endl;

  wxJMSCallbackStructure *cbStruct = (*it).second;
  WxJMSListener *classPtr = cbStruct->classPtr;
  // In one process (#983) data notices a handler causes go out as this
  // subscriber's tool, so that its own self filter drops them.
  std::unique_ptr<JMSPublisher::ActingTool> acting;
  if (MqttLink::localDelivery())
    acting.reset(new JMSPublisher::ActingTool(getMyName(), getMyID()));
  if (classPtr != NULL)
    (classPtr->*(cbStruct->funcPtr.classFunc))(msg);
  else
    (*cbStruct->funcPtr.staticFunc)(msg);
}

bool WxJMSSubscriber::messagingEnabled() {
  return p_messagingEnabled;
}
