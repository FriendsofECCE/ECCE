/**
 * @file 
 *
 *
 */
#ifndef WXJMSSUBSCRIBER_HH
#define WXJMSSUBSCRIBER_HH

#include <atomic>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>
  using std::map;
  using std::string;
  using std::less;

#include "wx/wx.h"
#include "wx/event.h"

#include "util/JMSMessage.H"
#include "wxgui/WxJMSListener.H"

class WxJMSSubscriber;
class JMSMessage;
class MqttEndpoint;


// Typedef to simplify dealing with maps
typedef map<string, wxJMSCallbackStructure*, less<string> > wxCbMap;



/**
 * This class provides asynchronous subscriptions using the pub/sub model.
 * This class allows only 1 subscription per topic (subscriptions are 
 * cached).  This class assumes that all registered callback functions 
 * are members of itself, so that means you need to inherit from 
 * WxJMSSubscriber if you want to subscribe with a callback function.
 */
class WxJMSSubscriber : public wxEvtHandler {

  public:

    WxJMSSubscriber(const string& toolName);   
    virtual ~WxJMSSubscriber();

    string getMyName() const;  
    string getMyID() const;
    bool   messagingEnabled();

    virtual bool subscribe(const char* topic, 
                   WxJMSListener *l, wxJmsCBFunc handler,
                   bool filterSelf = true);
    bool subscribe(const char* topic, 
                   wxJmsStaticCBFunc handler,
                   bool filterSelf = true);

    bool startSubscriber();
    void unsubscribe();

    // Messages that arrive now are kept for later.
    bool deferring() const;
    bool holdMessages();
    bool resumeMessaging();
    // On: callbacks wait instead of running (unlike holdMessages, nothing
    // is dropped); off: the waiting ones run, in order, from the event
    // loop, and are dropped if the subscriber is gone by then. Counted, so
    // overlapping waits end in any order: every on needs its off.
    void deferMessages(bool on);
    // The same for every subscriber of this process; each tool has its own.
    // Calls nest.
    static void deferAll(bool on);
    // See MqttEndpoint::answerAs.
    void answerAs(const string& alias, const string& topic);

  protected:
    // Messaging thread, on arrival, before the GUI thread sees the message.
    virtual void messageArrived(const string& topic, JMSMessage& msg);

  private:

    bool subscribeInternal(const char* topic, 
                           wxJMSCallbackStructure* cb,
                           bool filterSelf);
    void deliver(const string& topic, JMSMessage& msg);
    void runDeferred();

    wxCbMap cbStructs;               /**< holds the Ecce app's callback classes & 
                                      * functions - one pair for each 
                                      * subscription */
    std::atomic<int> p_deferring{0};    // GUI thread writes; any reads
    std::vector<std::pair<string, JMSMessage> > p_deferred;
    string p_toolName;               /**< Name of tool - used to stamp messages */
    bool p_messagingEnabled;         /**< Indicates if messaging is enabled */
    bool p_started;
    std::shared_ptr<MqttEndpoint> p_ep; /**< this subscriber's share of the
                                      * process's MQTT connection; messages
                                      * arrive on libmosquitto's thread and
                                      * are run on the GUI thread via
                                      * CallAfter */
}; 

#endif
