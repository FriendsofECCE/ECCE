#ifndef PROPERTYPANELFACTORY_H_
#define PROPERTYPANELFACTORY_H_

#include <set>
  using std::set;
#include <map>
  using std::map;
#include <vector>
  using std::vector;

#include <xercesc/dom/DOMDocument.hpp>
  using namespace xercesc;

#include "util/ParseException.H"


class PropertyPanel;


struct PropertyPanelDescription {
  string name;
  string className;
  bool consumer;
  bool allowPin;
  string group;   // heading in the Properties list; "Other" if none
  string entry;   // row shared with other panels (one method each); may be empty
  string xAxis, yAxis;   // axis titles (TablePlotPropertyPanel); may be empty
  set<string> properties;
};


class PropertyPanelFactory
{
  public:
    static PropertyPanelFactory& getPropertyPanelFactory();

    set<string> getPanelNamesForProperties(const vector<string>& keys);
    bool isRelevant(const string& key);

    PropertyPanel* createPropertyPanel(const string& name);

    // Position in PropertyPanelDescriptor.xml (-1 if unknown) and its group.
    int indexOf(const string& name) const;
    string groupOf(const string& name) const;
    //  The Properties list row a panel shares with others ("" if its own),
    //  and the panels of such a row in descriptor order.
    string entryOf(const string& name) const;
    vector<string> entryMembers(const string& entry) const;

  protected:
    PropertyPanelFactory();
    void readDescriptorFile(const string& file);
    void createPropertyPanelDescriptions(DOMDocument *doc);

  private:
    static PropertyPanelFactory *p_singleton;

    vector<PropertyPanelDescription*> p_panels; // indexed by doc order
    map<string, PropertyPanelDescription*> p_panelsByName; // indexed by name
};

#endif // PROPERTYPANELFACTORY_H_
