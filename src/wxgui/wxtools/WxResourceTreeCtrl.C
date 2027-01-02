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
#include <algorithm>
#include <chrono>

#if 000
#if defined(__GNUG__) && !defined(__APPLE__)
#pragma implementation "WxResourceTreeCtrl.C"
#endif
#endif

// For compilers that support precompilation, includes "wx/wx.h".
#include "wx/wxprec.h"

#ifdef __BORLANDC__
#pragma hdrstop
#endif

#ifndef WX_PRECOMP
#include "wx/wx.h"
#endif

#include <iostream>
using std::cerr;
#include <set>
using std::set;
using std::string;
using std::endl;

#include "wx/treectrl.h"

#include "util/Ecce.H"
#include "util/LocalData.H"
#include "util/ErrMsg.H"
#include "util/ETimer.H"
#include "util/TDateTime.H"
#include "util/Bookmark.H"
#include "util/ResourceUtils.H"
#include "util/StringConverter.H"

#include "dsm/BookmarkList.H"
#include "dsm/EDSIServerCentral.H"
#include "dsm/EDSIFactory.H"
#include "dsm/HistoryList.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/ResourceType.H"
#include "dsm/Resource.H"
#include "dsm/Session.H"
#include "dsm/TaskJob.H"
#include "dsm/VDoc.H"

#include <wx/settings.h>
#include "wxgui/ewxBitmap.H"
#include "wxgui/ewxTreeCtrl.H"
#include "wxgui/WxResourceImageList.H"
#include "wxgui/WxResourceStateImageList.H"
#include "wxgui/WxResourceTreeItemData.H"
#include "dsm/RunFolderCopy.H"
#include "wxgui/WxResourceTreeCtrl.H"
#include "wxgui/WxStateImageList.H"
#include "wxgui/WxState.H"


/**
 * Constructor.
 */
// A run folder that is a marked copy of a calculation (#1083) says so in
// its label; the name itself (rename, paths) stays the resource's.
wxString WxResourceTreeCtrl::itemLabel(Resource *resource)
{
  if (!resource) return "";
  string label = resource->getName();
  if (resource->getContentType() == ResourceDescriptor::CT_CALCULATION) {
    const string ns = VDoc::getEcceNamespace() + ":";
    string note = RunFolderCopy::copyNote(
        resource->getProp(ns + RunFolderCopy::COPY_OF),
        resource->getProp(ns + RunFolderCopy::COPY_ORIGIN));
    if (!note.empty()) label += "  (" + note + ")";
  }
  return wxString::FromUTF8(label.c_str());
}


WxResourceTreeCtrl::WxResourceTreeCtrl()
  : ewxTreeCtrl(), p_loadingChildren(false)
{

}


/**
 * Constructor.
 */
WxResourceTreeCtrl::WxResourceTreeCtrl(wxWindow* parent,
                                       wxWindowID id,
                                       const wxPoint& pos,
                                       const wxSize& size,
                                       long style,
                                       const wxValidator& validator,
                                       const wxString& name)
  : ewxTreeCtrl(), p_loadingChildren(false)
{
  Create(parent, id, pos, size, style, validator, name);
}


bool WxResourceTreeCtrl::Create(wxWindow* parent, wxWindowID id,
                                const wxPoint& pos, const wxSize& size,
                                long style, const wxValidator& validator,
                                const wxString& name)
{
  if (!ewxTreeCtrl::Create(parent, id, pos, size, style, validator, name)) {
    wxFAIL_MSG( wxT("WxResourceTreeCtrl creation failed") );
    return false;
  }

  // Somehow putting this space and indent setting in ewxTreeCtrl() won't work
  SetSpacing(8);
  SetIndent(ewxBitmap::scaled(20));

  // Image list for folder expand and collapse button (the native MSW tree
  // draws its own and has no button list)
#ifndef __WXMSW__
  wxImageList * butList = new wxImageList(12, 12, true);
  butList->Add(ewxBitmap("collapsed.xpm"));  // Button closed
  butList->Add(ewxBitmap("collapsed.xpm"));  // Button closed selected
  butList->Add(ewxBitmap("expanded.xpm"));  // Button expanded
  butList->Add(ewxBitmap("expanded.xpm"));  // Button expanded selected
  AssignButtonsImageList(butList);
#endif

  return true;
}


/**
 * Destructor.
 */
WxResourceTreeCtrl::~WxResourceTreeCtrl()
{
  clear();
}


/**
 * Clean up the memory before delete or re-init.
 */
void WxResourceTreeCtrl::clear()
{
  DeleteAllItems();
}


/**
 * Initialize setting and add roots.
 */
void WxResourceTreeCtrl::initialize(HistoryList * historyList,
                                    bool homeAsRoot,
                                    bool showRunStates,
                                    int treeSort)
{
  clear();

  p_historyList = historyList;
  p_homeAsRoot = homeAsRoot;
  p_showRunStates = showRunStates;
  p_treeSort = treeSort;

  // Image list for various resources nodes
  setImageList();

  // Since there can't be multiple roots in the wxTreeCtrl, one hidden root is
  // used as the parent of all the real server roots.
  AddRoot(wxT("GlobalRoot"), -1, -1, new WxResourceTreeItemData());
}


void WxResourceTreeCtrl::mountEDSIProviders()
{
  EDSIServerCentral servers;
  vector<Bookmark> * mount = servers.getEDSIProviders();

  vector<Bookmark>::iterator mountItor = mount->begin();
  for (;mountItor!= mount->end(); mountItor++) {
    addRoot(mountItor->getName(), mountItor->getUrl());
  }
  delete mount;
  autoOpen();
}


void WxResourceTreeCtrl::mountServerList(BookmarkList * serverList)
{
  if (serverList) {
    vector<Bookmark *>::iterator localMountItor =
      serverList->getBookmarks()->begin();
    for (;localMountItor!= serverList->getBookmarks()->end();) {
      if (!addRoot((*localMountItor)->getName(), (*localMountItor)->getUrl())) {
        serverList->getBookmarks()->erase(localMountItor);
      } else {
        localMountItor++;
      }
    }
  }
}


static bool isLocalDataFolder(const EcceURL& url)
{
  const string dir = LocalData::dir();
  if (dir.empty() || url.getProtocol().find("file") != 0) return false;
  string path = url.getFile();
  while (path.size() > 1 && path[path.size()-1] == '/') path.erase(path.size()-1);
  return path == dir;
}


/**
 * Add one more root to the TreeCtrl.
 *
 * There is no duplicate check in this function, don't know if it is necessary
 * to check if the server is already in the list.
 */
WxResourceTreeItemData * WxResourceTreeCtrl::addRoot(const string& name,
                                                     const EcceURL& url)
{
  string rootName = name;
  EcceURL rootUrl = url;
  if (p_homeAsRoot) {
    rootName = rootName + " - " + Ecce::serverUser();
    EDSIServerCentral servers;
    rootUrl = servers.getUserHome(url);
  } else if (isLocalDataFolder(url)) {
    // Local data: the folder's only content is users/local, so show the
    // user's projects directly.  Display only; every URL stays as it was.
    EDSIServerCentral servers;
    rootUrl = servers.getUserHome(url);
  }

  Resource * res = EDSIFactory::getResource(rootUrl);
  WxResourceTreeItemData * node = 0;
  if (res) {
    node = new WxResourceTreeItemData(res);
    
    wxTreeItemId itemId = AppendItem(GetRootItem(), rootName, -1, -1, node);
    setItemImages(itemId, node->getResource());
    
    SetItemHasChildren(itemId);
  }

  // @todo Lisong Need to know whether succeeded.
  return node;
}


WxResourceTreeItemData * WxResourceTreeCtrl::addServerRoot(const string& name,
    const string& ref, const string& user, const wxTreeItemId& after)
{
  const string key = serverRootKey(name, ref, user);
  if (WxResourceTreeItemData *kept = serverRootWithKey(key)) return kept;
  string label = name + " (ECCE server)";
  WxResourceTreeItemData * node = 0;
  if (!user.empty()) {
    EDSIServerCentral servers;
    EcceURL home = servers.getUserHome(EcceURL(ref + "Ecce/"));
    Resource * res = EDSIFactory::getResource(home);
    if (res) node = new WxResourceTreeItemData(res);
  }
  if (!node) {
    node = new WxResourceTreeItemData();
    label += " (not connected)";
  }
  node->setServer(name, ref);
  node->setRootKey(key, !user.empty());
  wxTreeItemId itemId = after.IsOk()
      ? InsertItem(GetRootItem(), after, label, -1, -1, node)
      : PrependItem(GetRootItem(), label, -1, -1, node);
  styleServerRoot(itemId, node, false);
  SetItemHasChildren(itemId);
  return node;
}


// An added SSH folder: its tree starts at the folder itself.  ref is its
// sftp:// address; connected is whether this session has logged in to it.
WxResourceTreeItemData * WxResourceTreeCtrl::addSshRoot(const string& name,
    const string& address, bool connected, bool connecting,
    const wxTreeItemId& after)
{
  const string key = sshRootKey(name, address, connected, connecting);
  if (WxResourceTreeItemData *kept = serverRootWithKey(key)) return kept;
  string label = name + " (SSH)";
  WxResourceTreeItemData * node = 0;
  if (connected) {
    Resource * res = EDSIFactory::getResource(EcceURL(address));
    if (res) node = new WxResourceTreeItemData(res);
  }
  if (!node) {
    node = new WxResourceTreeItemData();
    label += connecting ? " (connecting...)" : " (not connected)";
  }
  node->setServer(name, address);
  node->setRootKey(key, connected);
  wxTreeItemId itemId = after.IsOk()
      ? InsertItem(GetRootItem(), after, label, -1, -1, node)
      : PrependItem(GetRootItem(), label, -1, -1, node);
  styleServerRoot(itemId, node, true);
  SetItemHasChildren(itemId);
  return node;
}


// Own icon and ink per kind of root; the folder icons below it take the
// same ink (see inkFolders) so a project's location shows when the root has
// scrolled away.  A root without a resource is not connected: grey.
void WxResourceTreeCtrl::styleServerRoot(const wxTreeItemId& id,
    WxResourceTreeItemData * node, bool ssh)
{
  bool connected = node->getResource() != 0;
  int img = WxResourceImageList::getServerImageIndex(ssh, connected);
  SetItemImage(id, img, wxTreeItemIcon_Normal);
  SetItemImage(id, img + 1, wxTreeItemIcon_Selected);
  SetItemImage(id, img + 2, wxTreeItemIcon_Expanded);
  SetItemImage(id, img + 3, wxTreeItemIcon_SelectedExpanded);
  if (connected) {
    SetItemState(id, getStateIndex(node->getResource()));
  } else {
    SetItemTextColour(id, wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));
  }
}


void WxResourceTreeCtrl::inkFolders(const wxTreeItemId& child,
                                    const wxTreeItemId& parent)
{
  WxResourceTreeItemData * d = dynamic_cast<WxResourceTreeItemData *>(
      GetItemData(child));
  if (!d || !d->getResource()) return;
  // The server root is the ancestor just below the hidden tree root.
  wxTreeItemId top = parent;
  while (top.IsOk() && GetItemParent(top) != GetRootItem())
    top = GetItemParent(top);
  if (!top.IsOk() || top == GetRootItem()) return;
  WxResourceTreeItemData * r = dynamic_cast<WxResourceTreeItemData *>(
      GetItemData(top));
  if (!r || r->serverRef().empty()) return;
  int kind = r->serverRef().compare(0, 7, "sftp://") == 0 ? 1 : 2;
  int img = WxResourceImageList::getInkedImageIndex(d->getResource(), kind);
  if (img < 0) return;
  SetItemImage(child, img, wxTreeItemIcon_Normal);
  SetItemImage(child, img + 1, wxTreeItemIcon_Selected);
  SetItemImage(child, img + 2, wxTreeItemIcon_Expanded);
  SetItemImage(child, img + 3, wxTreeItemIcon_SelectedExpanded);
}


string WxResourceTreeCtrl::serverRootKey(const string& name, const string& ref,
                                         const string& user)
{
  return "ecce\n" + name + "\n" + ref + "\n" + user;
}


string WxResourceTreeCtrl::sshRootKey(const string& name, const string& address,
                                      bool connected, bool connecting)
{
  return "ssh\n" + name + "\n" + address + "\n" +
         (connected ? "1" : "0") + (connecting ? "1" : "0");
}


WxResourceTreeItemData * WxResourceTreeCtrl::serverRootWithKey(const string& key)
{
  wxTreeItemIdValue cookie;
  for (wxTreeItemId id = GetFirstChild(GetRootItem(), cookie); id.IsOk();
       id = GetNextChild(GetRootItem(), cookie)) {
    WxResourceTreeItemData * d =
      dynamic_cast<WxResourceTreeItemData *>(GetItemData(id));
    if (d && d->rootKey() == key) return d;
  }
  return 0;
}


// This runs from timers, also inside the wait for another machine's login,
// whose caller holds the item of the calculation it is for (#780): only the
// roots that changed may go.
wxTreeItemId WxResourceTreeCtrl::pruneServerRoots(const vector<string>& keys)
{
  vector<wxTreeItemId> all, gone;
  wxTreeItemId before;
  size_t next = 0;          // where in keys the last kept root is, plus one
  bool ordered = true;
  wxTreeItemIdValue cookie;
  for (wxTreeItemId id = GetFirstChild(GetRootItem(), cookie); id.IsOk();
       id = GetNextChild(GetRootItem(), cookie)) {
    WxResourceTreeItemData * d =
      dynamic_cast<WxResourceTreeItemData *>(GetItemData(id));
    if (!d || d->serverRef().empty()) { before = id; continue; }
    all.push_back(id);
    const size_t at = std::find(keys.begin(), keys.end(), d->rootKey()) - keys.begin();
    // A login whose folder could not be read is tried again.
    const bool unread = !d->getResource() && at < keys.size() &&
      d->wantsResource();
    if (at == keys.size() || unread) { gone.push_back(id); continue; }
    if (at < next) ordered = false;
    next = at + 1;
  }
  for (const wxTreeItemId& id : ordered ? gone : all) Delete(id);
  return before;
}


vector<string> WxResourceTreeCtrl::rootLabels()
{
  vector<string> out;
  wxTreeItemIdValue cookie;
  for (wxTreeItemId id = GetFirstChild(GetRootItem(), cookie); id.IsOk();
       id = GetNextChild(GetRootItem(), cookie))
    out.push_back(GetItemText(id).ToStdString());
  return out;
}


/**
 * Load the children of node.
 *
 * @param node The target parent node.
 * @param refresh Whether force to reload children from server.
 * @return Whether node can be opened, maynot because of authentication.
 */
bool WxResourceTreeCtrl::loadChildren(WxResourceTreeItemData * node, bool refresh)
{
  // Reentrancy guard -- see the .H file for the full story. findNode()'s
  // own SelectItem() call synchronously fires a tree-selection-changed
  // event back into the application, which can re-enter loadChildren()
  // while an outer call for a different node is still iterating its own
  // children vector below -- corrupting that iteration (confirmed via a
  // real core dump).
  //
  // Simply declining the reentrant call (as an earlier version of this
  // fix did) avoids the crash but silently drops real work: this is
  // usually the ONLY call that will ever load the just-selected node's
  // own children (findNode()'s own direct loadChildren() calls only
  // cover nodes further up the path, not the target itself) --
  // confirmed live: "Show ECCE Internal Files" stopped crashing but
  // then never actually showed anything, because the load that would
  // have populated it was the one being declined every time.
  //
  // Defer instead of dropping: re-resolve the node by URL (not the raw
  // pointer, which may not survive to the next idle event) once the
  // current, still-unwinding call stack is done, and load it then, via
  // a direct loadChildren() call rather than another findNode() (which
  // would re-trigger SelectItem() and this same reentrancy).
  if (p_loadingChildren) {
    EcceURL deferredUrl = node->getUrl();
    CallAfter([this, deferredUrl]() { retryLoadChildren(deferredUrl); });
    return false;
  }
  p_loadingChildren = true;

  // If refresh, clear the children first
  if (refresh) {
    DeleteChildren(node->GetId());
  }
  // If not refresh and has children already, return without doing anything
  else if (GetChildrenCount(node->GetId(), false) != 0) {
    p_loadingChildren = false;
    return true;
  }

#ifdef cputimetest
  ETimer timer;
  timer.start();
#endif

  // getResource() can legitimately return null -- confirmed via a real
  // core dump, hit during Organizer's own automatic startup tree-load
  // (mountEDSIProviders() -> autoOpen() -> findNode() -> here), when the
  // resource failed to load (e.g. the data server wasn't reachable/ready
  // yet). Previously dereferenced unconditionally.
  Resource * resource = node->getResource();
  if (resource == 0) {
    p_loadingChildren = false;
    return false;
  }

  const auto treeStarted = std::chrono::steady_clock::now();
  vector<Resource *> * children = resource->getChildren(refresh);
  const auto childrenLoaded = std::chrono::steady_clock::now();

#ifdef cputimetest
  timer.stop();
  cerr << "elapsed get children " << timer.elapsedTime() << endl
       << "cput get children " << timer.CPUTime() << endl;
  timer.reset();
  timer.start();
#endif
  
  if (children != 0) {
    vector<Resource *>::iterator resItor = children->begin();
    for (; resItor!= children->end(); resItor++) {
      WxResourceTreeItemData * childNode = new WxResourceTreeItemData(*resItor);
      wxTreeItemId itemId = AppendItem(node->GetId(), itemLabel(*resItor),
                                       -1, -1, childNode);
      setItemImages(itemId, *resItor);
      inkFolders(itemId, node->GetId());
      
      setExpandable(childNode);
    }
    SortChildren(node->GetId());
  }

#ifdef cputimetest
  timer.stop();
  cerr << "create tree  nodes..." << timer.elapsedTime() << endl;
#endif

  if (getenv("ECCE_TEST_ORGANIZER_TIMING"))
    cerr << "tree-profile rows=" << (children ? children->size() : 0)
         << " children=" << std::chrono::duration<double>(childrenLoaded - treeStarted).count()
         << " icons-sort=" << std::chrono::duration<double>(std::chrono::steady_clock::now() - childrenLoaded).count() << endl;
  p_loadingChildren = false;
  return children != 0;
}


/**
 * Retry helper for loadChildren()'s reentrancy guard. See the .H file
 * and loadChildren()'s own comment for the full history: this can't
 * just decline the reentrant call (silently drops the only load that
 * would ever populate the target node) or defer a fixed number of
 * times (a real, live-confirmed case: "Show ECCE Internal Files"
 * toggled more than twice in quick succession, via the menu's
 * startDisabler()/stopDisabler() bracketing each individual click but
 * not the async tree rebuild each one kicks off, so nothing stops a
 * third click before the first two have finished settling). Keep
 * re-deferring via CallAfter, however many times it takes, until no
 * rebuild is in flight, then load using the most recently requested
 * URL -- not the raw node pointer, which may not survive to the next
 * idle event, and not another findNode() call, which would re-trigger
 * the SelectItem()-driven reentrancy this whole mechanism exists to
 * avoid.
 */
void WxResourceTreeCtrl::retryLoadChildren(const EcceURL& url)
{
  if (p_loadingChildren) {
    CallAfter([this, url]() { retryLoadChildren(url); });
    return;
  }
  WxResourceTreeItemData * target = findNode(url, false, false);
  if (target != 0)
    loadChildren(target, false);
}


/**
 * Load the node into the tree in the fastest way.
 *
 * This function will add a node into the gui tree. This function should only 
 * be used when a new Resource is created and the tree needs to be updated.
 *
 * If the node is already in the tree or if the parent is not loaded yet,
 *   just return and don't do anything.
 * Otherwise load it in the treectrl.
 *
 * @param url The child node's url.
 * @return pointer to the newly added resource tree item, 0 if no need to add
 */
WxResourceTreeItemData * WxResourceTreeCtrl::addToTree(const EcceURL & url)
{
  EDSIFactory::createPoolResource(url);

  // See if the node is ready in the tree, if so no need to do anything.
  WxResourceTreeItemData * ret = findNode(url, false, false);
  if (ret != 0)
    return ret;

  // Try to find its parent without going back to server.
  WxResourceTreeItemData * parent = findNode(url.getParent(), false, false);
  // If didn't find, no need to add that node.
  if (parent == 0)
    return 0;
  
  vector<Resource *> * children = parent->getResource()->getCachedChildren();

  if (children != 0) {

    Resource * resource = EDSIFactory::getResource(url);
    ret = new WxResourceTreeItemData(resource);
    wxTreeItemId itemId = AppendItem(parent->GetId(), itemLabel(resource),
                                     -1, -1, ret);
    setItemImages(itemId, resource);
    inkFolders(itemId, parent->GetId());
    
    setExpandable(ret);
    SortChildren(parent->GetId());
  }

  return ret;
}


/**
 * Remove the node from the tree in the fastest way.
 *
 * This function will remove the node from the gui tree. Delete the file
 * from server if the deleteFromServer is set. Otherwise it will assume
 * the file is already deleted and just remove the Resource object in the
 * resource pool.
 *
 * @param url The child node's url.
 */
bool WxResourceTreeCtrl::removeFromTree(const EcceURL & url,
                                        bool deleteFromServer, string *why)
{
  // See if the node is in the tree, if not no need to do anything.
  // GDB 2/11/13 pass loadFromServer as true or sometimes the node isn't found
  WxResourceTreeItemData * node = findNode(url, false, true);
  if (node == 0)
    return true;

  // Find its parent without going back to server.
  WxResourceTreeItemData * parent = getParent(node);
  const bool selected = getSelection()->getUrl() == url;
  if (selected)
    SelectItem(parent->GetId());

  if (deleteFromServer) {
    // A failed delete leaves it on disk: the node stays, so the tree does
    // not claim it is gone.
    Resource * res = node->getResource();
    if (res && !res->remove()) {
      if (why) *why = res->messages();
      if (selected) SelectItem(node->GetId());
      return false;
    }
  }
  else
    EDSIFactory::removePoolResource(url);

  Delete(node->GetId());

  return true;
}


/**
 * Automatically open to the resource tree either to the last place the user
 * was working on, if failed then open to the default home area.
 */
/**
 * A remembered location can be under some OTHER server login's
 * /users/<name> tree -- e.g. the Unix account's own last folder,
 * reopened after this session ended up authenticated as a different
 * server login (live report: correct password, but "I still don't get
 * access to my files", because the remembered folder was /Ecce/users/
 * andy while the session had authenticated as stud1). A location
 * outside /users entirely (structure library, GBSL, ...) is unaffected.
 */
static bool isUnderAnotherUsersHome(const EcceURL& url)
{
  EDSIServerCentral servers;
  EcceURL home = servers.getDefaultUserHome();
  if (url.isChildOrMe(home.toString())) {
    return false;
  }
  return url.isChildOf(home.getParent());
}


bool WxResourceTreeCtrl::autoOpen()
{
  WxResourceTreeItemData * autoOpenNode = 0;
  if (p_historyList && p_historyList->size() > 0) {
    EcceURL url = p_historyList->pop();
    if (!isUnderAnotherUsersHome(url)) {
      autoOpenNode = findNode(url, true);
    }
    // else: someone else's /users/<name> folder -- fall through to the
    // default home area below, exactly as if the location were not
    // found.
  }

  // We'll be nice and try to open to a default location on the first
  // mount point if autoOpenNode is still 0.
  // If the user cancels out of authenticating from the above call to
  // findNode, they will probably have to authenticate again here which is
  // confusing and obnoxious but hopefully won't happen often.
  if (autoOpenNode == 0) {
    EDSIServerCentral servers;
    EcceURL url = servers.getDefaultUserHome();
    autoOpenNode = findNode(url, true);
  }
  return autoOpenNode != 0;
}


/**
 * Find the target url recursively.
 *
 * Will load the nodes on the path from server if not loaded.
 * Start searching from the hidden root.
 * @param targetUrl The target URL.
 * @param openWhenFound When found whether open the target (default true).
 * @param loadFromServer Whether load the children from server (default true).
 * @return The target node, 0 if not found.
 */
WxResourceTreeItemData * WxResourceTreeCtrl::findNode(const EcceURL & targetUrl,
                                                      bool openWhenFound,
                                                      bool loadFromServer)
{
  return findNode(targetUrl, dynamic_cast<WxResourceTreeItemData *>
                  (GetItemData(GetRootItem())), openWhenFound, loadFromServer);
}


/**
 * Find the target url recursively.
 *
 * @param targetUrl The target URL.
 * @param current The current node's ID.
 * @param openWhenFound When found whether open the target (default true).
 * @param loadFromServer Whether load the children from server (default true).
 * @return The target node, 0 if not found
 */
WxResourceTreeItemData *
WxResourceTreeCtrl::findNode(const EcceURL & targetUrl,
                             WxResourceTreeItemData * current,
                             bool openWhenFound,
                             bool loadFromServer)
{
  // A server root that is not connected has no resource, so its URL is
  // empty like the hidden root's; taken for the hidden root it would walk
  // the roots again, itself included, without end.  It holds nothing.
  const bool hidden = current == GetItemData(GetRootItem());
  if (!hidden && !current->getResource()) return 0;
  EcceURL currentUrl = current->getUrl();

  WxResourceTreeItemData * result = 0;

  if (targetUrl == currentUrl) {
    if (openWhenFound) {
      // SelectItem() fires wxEVT_TREE_SEL_CHANGED synchronously, which
      // re-enters onSelectionChange() -> loadChildren() for whatever
      // node is now selected -- a DIFFERENT reentrancy path than the
      // one loadChildren()'s own guard was written for (that one
      // guards loadChildren() against itself; here findNode(), not
      // loadChildren(), is what's on the stack when the reentrant
      // event fires, so that guard was never engaged). Confirmed via a
      // real core dump: the reentrant loadChildren() call crashed
      // iterating a children vector corrupted by this same recursive
      // findNode()/autoOpen() traversal still being mid-flight.
      // Reusing the same p_loadingChildren flag here blocks just this
      // reentrant call, not findNode()'s own direct loadChildren()
      // calls elsewhere in this function -- the outer traversal is
      // already correctly populating the tree, so silently declining
      // the reentrant load loses no real work, same reasoning as
      // loadChildren()'s own guard.
      p_loadingChildren = true;
      SelectItem(current->GetId());
      p_loadingChildren = false;

      // open projects/sessions in the tree when they are created on the
      // assumption the user most likely will want to work in it
      Resource * res = current->getResource();
      if (res->getContentType()==ResourceDescriptor::CT_PROJECT ||
          res->getContentType()==ResourceDescriptor::CT_SESSION)
        Expand(current->GetId());
    }
    result = current;
  }
  else if (hidden) {
    // The hidden root.  Its item data's id is not the root's id on wxMSW
    // (no child is found under it there), so walk GetRootItem() itself.
    wxTreeItemIdValue cookie;
    wxTreeItemId rootId = GetRootItem();
    for (wxTreeItemId childId = GetFirstChild(rootId, cookie);
         childId.IsOk(); childId = GetNextChild(rootId, cookie)) {
      WxResourceTreeItemData * childNode =
        dynamic_cast<WxResourceTreeItemData *>(GetItemData(childId));
      result = findNode(targetUrl, childNode, openWhenFound, loadFromServer);
      if (result)
        break;
    }
  }
  else if (targetUrl.isChildOf(currentUrl)) {
    if (loadFromServer)
      loadChildren(current, false);
    if (openWhenFound)
      Expand(current->GetId());
    wxTreeItemIdValue cookie;
    wxTreeItemId childId = GetFirstChild(current->GetId(), cookie);
    for (; childId.IsOk(); childId = GetNextChild(current->GetId(), cookie)) {
      WxResourceTreeItemData * childNode = 
        dynamic_cast<WxResourceTreeItemData *>(GetItemData(childId));
      result = findNode(targetUrl, childNode, openWhenFound, loadFromServer);
      if (result)
        break;
    }
  }
  return result;
}


/**
 * Get the parent of current node.
 *
 * In the old design, since TNodes don't have back pointers, trying to find
 * parent is done by searching the tree. Now since wxTreeCtrl provided the
 * function, there is no need to do the search.
 */
WxResourceTreeItemData * WxResourceTreeCtrl::getParent(WxResourceTreeItemData * child)
{
  WxResourceTreeItemData * ret = child;
  wxTreeItemId parentId = GetItemParent(child->GetId());
  // Never return wxTreeCtrl root, stop at server root level which are children
  // of the real root
  if (parentId != GetRootItem()) {
    ret = dynamic_cast<WxResourceTreeItemData *>(GetItemData(parentId));
  }
  return ret;
}


/**
 * Get the server root of current node.
 *
 * Instead of comparing the URL string, this function use the get parent
 * approach to traverse along the path back to the root.
 */
WxResourceTreeItemData * WxResourceTreeCtrl::getServerRoot(WxResourceTreeItemData * child)
{
  wxTreeItemId currentId;
  if (child == 0) {
    currentId = GetSelection();
  }
  else {
    currentId = child->GetId();
  }
  // wxMSW starts with nothing selected; the parent of an invalid item is
  // invalid, so the walk below would never reach the root.  Take the first
  // server root instead.
  if (!currentId.IsOk()) {
    wxTreeItemIdValue cookie;
    currentId = GetFirstChild(GetRootItem(), cookie);
    if (!currentId.IsOk())
      return 0;
  }
  wxTreeItemId parentId = GetItemParent(currentId);
  while (parentId.IsOk() && parentId != GetRootItem()) {
    currentId = parentId;
    parentId = GetItemParent(currentId);
  }
  return dynamic_cast<WxResourceTreeItemData *>(GetItemData(currentId));
}


/**
 * Get the server root name of current node.
 */
string WxResourceTreeCtrl::getServerRootName(WxResourceTreeItemData * child)
{
  return string(GetItemText(getServerRoot(child)->GetId()).c_str());
}


/**
 * Select the parent of current selection, skip if it is already at root
 */
void WxResourceTreeCtrl::selectParent()
{
  if (canSelectParent()) {
    SelectItem(GetItemParent(GetSelection()));
  }
}


/**
 * Check if the current selection is one of the server roots
 */
bool WxResourceTreeCtrl::canSelectParent()
{
  return GetItemParent(GetSelection()) != GetRootItem();
}


/**
 * Go to the user's home directory
 *
 * @param useDefaultServer When it is true, go to the home on the first server
 *                         in the server list;
 *                         When it is false, go to the home on the server that
 *                         contains the currently selected node;
 *                         Default is false.
 */
WxResourceTreeItemData * WxResourceTreeCtrl::openHome(bool useDefaultServer)
{
  WxResourceTreeItemData * homeNode;
  EDSIServerCentral servers;
  if (useDefaultServer) {
    EcceURL url = servers.getDefaultUserHome();
    homeNode = findNode(url, true);
  }
  else {
    WxResourceTreeItemData * root = getServerRoot();
    homeNode = 0;
    if (root && p_homeAsRoot) {
      homeNode = findNode(root->getUrl(), true);
    }
    else if (root) {
      homeNode = findNode(servers.getUserHome(root->getUrl()),true);
    }

    // If can't find user home dir on this server, load home on default server
    if (!homeNode)
      homeNode = findNode(servers.getDefaultUserHome(), true);
  }

  // If still can't find user home dir on this server, load root
  if (!homeNode) {
    homeNode = getServerRoot();
  }
  if (!homeNode)
    return 0;

  loadChildren(homeNode, false);

  wxTreeItemId homeId = homeNode->GetId();

  Expand(homeId);

  SelectItem(homeId);
  //  EnsureVisible(homeId);

  return homeNode;
}


/**
 * Refresh the node by update the node's properties and
 * reload the children from server.
 */
void WxResourceTreeCtrl::refresh(WxResourceTreeItemData * node)
{
  if (node == 0) {
    node = dynamic_cast<WxResourceTreeItemData *>(GetItemData(GetSelection()));
  }

  if (setExpandable(node)) {
    // loadChildren(node, true) deletes and rebuilds *every* direct child of
    // node, not just the one that actually changed -- freshly-rebuilt items
    // default to collapsed, so any sibling the user had expanded (e.g. a
    // second job directory open alongside the one they're actually working
    // in) silently collapses too. Recording which children were expanded
    // beforehand and re-expanding their same-URL replacements afterward
    // fixes this without changing refresh()'s actual reload semantics --
    // GitHub #1, reported originally in 2013 ("creating a new directory
    // causes all open directories lower in rank to auto-close"), still
    // reproducible via the exact mechanism this fixes: CalcMgr::
    // createResource() calls refresh(parent), and parent is whatever's
    // currently selected -- typically the shared parent directory you
    // right-clicked to create the new child under, not just the new child
    // itself.
    std::set<string> expandedUrls;
    {
      wxTreeItemId nodeId = node->GetId();
      wxTreeItemIdValue cookie;
      wxTreeItemId childId = GetFirstChild(nodeId, cookie);
      for (; childId.IsOk(); childId = GetNextChild(nodeId, cookie)) {
        if (IsExpanded(childId)) {
          WxResourceTreeItemData * child =
            dynamic_cast<WxResourceTreeItemData *>(GetItemData(childId));
          if (child && child->getResource())
            expandedUrls.insert(child->getResource()->getURL().toString());
        }
      }
    }

    loadChildren(node, true);
    wxTreeItemId nodeId = node->GetId();
    wxTreeItemIdValue cookie;
    wxTreeItemId childId = GetFirstChild(nodeId, cookie);
    for (; childId.IsOk(); childId = GetNextChild(nodeId, cookie)) {
      WxResourceTreeItemData * child =
        dynamic_cast<WxResourceTreeItemData *>(GetItemData(childId));
      child->getResource()->clearChildren();
      DeleteChildren(childId);
      // Re-expanding triggers the normal wxEVT_TREE_ITEM_EXPANDING handler
      // (CalcMgr::OnTreectrlItemExpanding), which lazily loads this child's
      // own children exactly as if the user had expanded it themselves.
      if (expandedUrls.count(child->getResource()->getURL().toString()))
        Expand(childId);
    }
  }

  if (node->getResource()->hasAccess())
    refreshState(node);

  wxTreeItemId nodeId = node->GetId();
  // Do not refresh root node's label.
  if (GetItemParent(nodeId) != GetRootItem())
    SetItemText(node->GetId(), itemLabel(node->getResource()));
}



/**
 * Set the node's expand/collapse button.
 *
 * @return whether the node is expandable
 */
bool WxResourceTreeCtrl::setExpandable( WxResourceTreeItemData * node )
{
  ResourceType * resType = node->getResource()->getDescriptor();
  wxTreeItemId id = node->GetId();
  bool ret = false;
  ret = resType->getIsExpandable();
  SetItemHasChildren(id, ret);
  return ret;
}


void WxResourceTreeCtrl::recolorStatePixmaps()
{
  WxStateImageList::refresh();
}


int WxResourceTreeCtrl::OnCompareItems(const wxTreeItemId& item1,
                                       const wxTreeItemId& item2)
{
  WxResourceTreeItemData *node1 =
    dynamic_cast<WxResourceTreeItemData *>(GetItemData(item1));
  Resource * res1 = node1->getResource();

  WxResourceTreeItemData *node2 =
    dynamic_cast<WxResourceTreeItemData *>(GetItemData(item2));
  Resource * res2 = node2->getResource();

  int ret = 0;

  // Sort session tasks first
  // Assume the parent is the session resource
  Resource * parentRes = getParent(node1)->getResource();
  if (parentRes->getDescriptor()->getIsSessionBased ()) {
    string index1 = res1->getProp(VDoc::getDcQualifierNamespace() + ":taskIndex");
    string index2 = res2->getProp(VDoc::getDcQualifierNamespace() + ":taskIndex");
    if (index1 != "" && index2 != "") {
      int left = 0;
      int right = 0;
      StringConverter::toInt(index1, left);
      StringConverter::toInt(index2, right);
      ret = left - right;
    }
    else if (index1 == "") {
      ret = -1;
    }
    else if (index2 == "") {
      ret = 1;
    }
  }

  // Sort other Resources based on the p_treeSort
  if (ret == 0) {
    switch(p_treeSort) {
    case 0:
    case 1:
      ret = node1->getResource()->getDescriptor()->getSortPriority() -
        node2->getResource()->getDescriptor()->getSortPriority();
      if (ret == 0)
        ret = StringConverter::compare(node1->getName(), node2->getName(), false);
      break;
    case 2:
    case 3:
      ret = StringConverter::compare(node1->getName(), node2->getName(), false);
      break;
    case 4:
    case 5:
      TDateTime * time1 = node1->getResource()->getModifiedDate();
      TDateTime * time2 = node2->getResource()->getModifiedDate();
      if (time1 && time2)
        ret = time1->compare(*time2);
      delete time1;
      delete time2;
      break;
    }
    // Reverse the odd ones
    if (p_treeSort%2 == 1)
      ret = -ret;
  }

  return ret;
}


void WxResourceTreeCtrl::refreshState(WxResourceTreeItemData * node)
{
  setItemImages(node->GetId(), node->getResource());
}


// The resource icon is in the normal image list; the run state is the tree's
// state image, drawn before it, and only on items that have one.
void WxResourceTreeCtrl::setItemImages(const wxTreeItemId& itemId,
                                       Resource * resource)
{
  int resIcon = WxResourceImageList::getImageIndex(resource);
  SetItemImage(itemId, resIcon, wxTreeItemIcon_Normal);
  SetItemImage(itemId, resIcon+1, wxTreeItemIcon_Selected);
  SetItemImage(itemId, resIcon+2, wxTreeItemIcon_Expanded);
  SetItemImage(itemId, resIcon+3, wxTreeItemIcon_SelectedExpanded);
  SetItemState(itemId, getStateIndex(resource));
}


/**
 * Set the sort method and sort the tree
 */
void WxResourceTreeCtrl::setTreeSort(int treeSort)
{
  p_treeSort = treeSort;
  if (GetCount() != 0) {
    sortTree(GetRootItem());
  }
  ScrollTo(GetSelection());
}


/**
 * Recursively sort the tree
 */
void WxResourceTreeCtrl::sortTree(wxTreeItemId nodeId)
{
  // Server roots order shouldn't change
  if (nodeId != GetRootItem())
    SortChildren(nodeId);
  wxTreeItemIdValue cookie;
  wxTreeItemId childId = GetFirstChild(nodeId, cookie);
  for (; childId.IsOk(); childId = GetNextChild(nodeId, cookie)) {
    sortTree(childId);
  }
}


WxResourceTreeItemData * WxResourceTreeCtrl::getSelection()
{
  if (!GetSelection().IsOk())
    openHome(true);
  
  return dynamic_cast<WxResourceTreeItemData *>
    (GetItemData(GetSelection()));
}


void WxResourceTreeCtrl::setImageList()
{
  SetImageList(WxResourceImageList::getImageList());
  SetStateImageList(p_showRunStates ? WxStateImageList::getImageList() : NULL);
}


int WxResourceTreeCtrl::getStateIndex(Resource * resource)
{
  TaskJob * taskJob = p_showRunStates ? dynamic_cast<TaskJob*>(resource) : 0;
  if (!taskJob) return wxTREE_ITEMSTATE_NONE;

  int state = taskJob->getState();
  if (state == ResourceDescriptor::STATE_RUNNING &&
      p_outOfContact && p_outOfContact(resource))
    state = WxState::OUT_OF_CONTACT;
  return state;
}

