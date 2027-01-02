/**
 * @file
 * @author Lisong Sun
 *
 * A subclass derived from ewxTreeCtrl that manage Ecce Resource.
 * It populates the resource tree on the ewxTreeCtrl widget and handles
 * all the tree related events.
 *
 * Relationship between this class and the old gui design:
 * This class will stop using ITraversable interface under dsm and kind of
 * replace the ITravTreeWrapper2 class too.
 *
 * When dealing with tree nodes, there are two options, one is to use
 * the WxResourceTreeItemData which is derived from wxTreeItemData and contains
 * a dsm/Resource obj, the other is to use the wxTreeItemId that corresponse
 * to each node. I decided to use WxResourceTreeItemData. That is why there
 * is no usage of wxTreeItemId in this interface.
 *
 */

#ifndef WXRESOURCETREECTRL_H
#define WXRESOURCETREECTRL_H

#include <functional>
#include <string>
using std::string;

#include "wx/treectrl.h"

#include "dsm/ResourceDescriptor.H"

#include "wxgui/ewxTreeCtrl.H"


class BookmarkList;
class EcceURL;
class HistoryList;
class Resource;
class WxResourceTreeItemData;


class WxResourceTreeCtrl : public ewxTreeCtrl
{
public:

  WxResourceTreeCtrl(wxWindow* parent, wxWindowID id = wxID_ANY,
                     const wxPoint& pos = wxDefaultPosition,
                     const wxSize& size = wxDefaultSize,
                     long style = wxTR_HAS_BUTTONS|wxTR_HIDE_ROOT|wxTR_NO_LINES,
                     const wxValidator& validator = wxDefaultValidator,
                     const wxString& name = "treeCtrl");
  bool Create(wxWindow* parent, wxWindowID id = wxID_ANY,
              const wxPoint& pos = wxDefaultPosition,
              const wxSize& size = wxDefaultSize,
              long style = wxTR_HAS_BUTTONS|wxTR_HIDE_ROOT|wxTR_NO_LINES,
              const wxValidator& validator = wxDefaultValidator,
              const wxString& name = "treeCtrl");
  virtual ~WxResourceTreeCtrl();

  // The tree's label for a resource: its name, plus a note on a run-folder
  // copy of a calculation.
  static wxString itemLabel(Resource *resource);
  
  virtual void initialize(HistoryList * historyList = 0,
                          bool homeAsRoot = false,
                          bool showRunStates = true,
                          int treeSort = 0);
  virtual void mountEDSIProviders();
  virtual void mountServerList(BookmarkList * serverList);

  virtual WxResourceTreeItemData * addRoot(const string& name,
                                           const EcceURL& url);

  // A root for an added ECCE server: connected at the home of user, or,
  // with user empty, a "(not connected)" placeholder without a resource.
  // Both keep a root made earlier with the same arguments, and place a new
  // one after `after` (first when that is not valid).
  WxResourceTreeItemData * addServerRoot(const string& name, const string& ref,
                                         const string& user,
                                         const wxTreeItemId& after);
  WxResourceTreeItemData * addSshRoot(const string& name, const string& address,
                                      bool connected, bool connecting,
                                      const wxTreeItemId& after);
  static string serverRootKey(const string& name, const string& ref,
                              const string& user);
  static string sshRootKey(const string& name, const string& address,
                           bool connected, bool connecting);
  /** Removes the server roots that are not in `keys`; all of them when their
   *  order changed.  Returns the last root before them. */
  wxTreeItemId pruneServerRoots(const vector<string>& keys);
  WxResourceTreeItemData * serverRootWithKey(const string& key);
  vector<string> rootLabels();

  virtual bool loadChildren(WxResourceTreeItemData * node,
                            bool refresh = false);

  virtual WxResourceTreeItemData * addToTree(const EcceURL & url);
  virtual bool removeFromTree(const EcceURL & url, bool deleteFromServer,
                              string *why = 0);

  virtual WxResourceTreeItemData * findNode(const EcceURL & targetUrl,
                                            bool openWhenFound = true,
                                            bool loadFromServer = true);

  virtual WxResourceTreeItemData * getParent(WxResourceTreeItemData * child);

  virtual WxResourceTreeItemData * getServerRoot(WxResourceTreeItemData * child = 0);
  virtual string getServerRootName(WxResourceTreeItemData * child = 0);

  virtual void selectParent();
  virtual bool canSelectParent();

  virtual WxResourceTreeItemData * openHome(bool useDefaultServer = false);

  /*
   * @warning this function will invalidate all the WxResourceTreeItemData *
   *          reference to its children since it will delete all children and
   *          reinsert all children. Use with care.
   */
  virtual void refresh(WxResourceTreeItemData * node = 0);

  virtual bool setExpandable(WxResourceTreeItemData * node);

  virtual void recolorStatePixmaps();

  virtual void refreshState(WxResourceTreeItemData * node);

  virtual void setTreeSort(int treeSort);

  virtual WxResourceTreeItemData * getSelection();


protected:

  WxResourceTreeCtrl();

#ifdef __WXMSW__
  //  wxMSW's tree has its own Freeze(), after which the native control
  //  came back scrolled elsewhere.  The Organizer freezes it on every
  //  selection, so the plain window freeze (WM_SETREDRAW) is used instead.
  virtual void DoFreeze() wxOVERRIDE { wxWindow::DoFreeze(); }
  virtual void DoThaw() wxOVERRIDE { wxWindow::DoThaw(); }
#endif

  virtual void clear();

  virtual bool autoOpen();

  virtual WxResourceTreeItemData * findNode(const EcceURL & targetUrl,
                                            WxResourceTreeItemData * current,
                                            bool openWhenFound = true,
                                            bool loadFromServer = true);

  virtual void sortTree(wxTreeItemId nodeId);

  virtual int OnCompareItems(const wxTreeItemId& item1,
                             const wxTreeItemId& item2);

  void setImageList();

public:
  // True for a running calculation whose monitor is out of contact (#284);
  // the tree then shows WxState::OUT_OF_CONTACT for it.  Set by the
  // Organizer, which hears it from the job store.
  void setOutOfContactTest(std::function<bool(Resource*)> test)
  { p_outOfContact = test; }

protected:
  int getStateIndex(Resource * resource);
  void setItemImages(const wxTreeItemId& itemId, Resource * resource);
  void styleServerRoot(const wxTreeItemId& id, WxResourceTreeItemData * node,
                       bool ssh);
  void inkFolders(const wxTreeItemId& child, const wxTreeItemId& parent);

private:
  
  HistoryList * p_historyList;
  bool p_deepTraverse;
  bool p_homeAsRoot;
  bool p_showRunStates;
  std::function<bool(Resource*)> p_outOfContact;
  int p_treeSort;
  // Guards against a real, confirmed reentrancy crash: findNode()'s own
  // SelectItem() call synchronously fires a tree-selection-changed
  // event back into the application (CalcMgr::OnTreectrlSelChanged ->
  // onSelectionChange), which can call back into loadChildren() while
  // an outer loadChildren() call for a different node is still
  // iterating its own children vector -- corrupting that iterator.
  // Confirmed via a real core dump (SIGSEGV dereferencing a freed/
  // invalidated iterator in loadChildren()'s for loop), triggered live
  // by Organizer's "Show ECCE Internal Files" menu item.
  bool p_loadingChildren;

  // Retry helper for loadChildren()'s reentrancy guard: re-checks
  // p_loadingChildren and, if a rebuild is still in flight, re-defers
  // itself via CallAfter as many times as it takes -- unlike a
  // fixed-depth nested guard, this has no limit on how many overlapping
  // toggles (e.g. rapidly clicking "Show ECCE Internal Files" more than
  // twice) it can ride out before finally loading. See loadChildren()'s
  // own comment for the full history of why this can't just decline or
  // drop the reentrant call.
  void retryLoadChildren(const EcceURL& url);
};

#endif
