/**
 * @file
 * @author Lisong Sun
 *
 * A subclass derived from wxTreeItemData that contains a Resource pointer.
 * This class will be used by WxResourceTreeCtrl to construct a tree.
 *
 */

#ifndef WXRESOURCETREEITEMDATA_H
#define WXRESOURCETREEITEMDATA_H

#include <string>
using std::string;

#include "wx/treectrl.h"


class Resource;
class EcceURL;

class WxResourceTreeItemData : public wxTreeItemData
{
public:
  WxResourceTreeItemData(Resource * resource = NULL);
  
  virtual ~WxResourceTreeItemData();
  
  virtual Resource * getResource();

  EcceURL getUrl() const;

  string getName() const;

  // Root of an ECCE server the user added (#767): its EcceURL::getRef(),
  // and the name from the server list.  Without a resource the server is
  // not connected.
  void setServer(const string& name, const string& ref) { p_serverName = name; p_serverRef = ref; }
  const string& serverRef() const { return p_serverRef; }
  // What the root was made from; the same key means it need not be remade.
  void setRootKey(const string& key, bool loggedIn) {
    p_rootKey = key; p_wantsResource = loggedIn; }
  bool wantsResource() const { return p_wantsResource; }
  const string& rootKey() const { return p_rootKey; }
  const string& serverName() const { return p_serverName; }
  
protected:
  Resource * p_resource;
  string p_serverRef;
  string p_rootKey;
  bool p_wantsResource = false;
  string p_serverName;
};

#endif
