#ifndef PROPERTYTASK_H
#define PROPERTYTASK_H

#include <string>
  using std::string;
#include <vector>
  using std::vector;
#include <map>
#include <set>
  using std::map;
  using std::less;

#include "dsm/ChemistryTask.H"
#include "dsm/IPropCalculation.H"
#include "dsm/ResourceDescriptor.H"

#include "util/EcceURL.H"

class PropValue;
class PropString;
class PropVector;
class PropVecString;
class PropTable;
class PropVecTable;
class PropVecGrid;
class PropTSTable;
class PropTSVecTable;
class PropTSVecString;
class PropTSVector;
class PropTSVecVector;
class PropTSVecTable;
class TProperty;
class PropertyDoc;

class PropertyTask : public ChemistryTask,
                     public IPropCalculation
{
  public:
      virtual ~PropertyTask();

      // IPropCalculation virtuals
      virtual vector<string> propertyNames();
      virtual TProperty* getProperty(const string& name);
      /// Names of the stored and the already loaded properties, by one listing.
      /// Unlike propertyNames() it neither loads a property nor opens results.h5.
      std::set<string> storedPropertyNames();
      /// The property is in memory: getProperty() costs no read.
      bool isLoaded(const string& name) const
      {
        const auto found = p_properties.find(name);
        return found != p_properties.end() && found->second != 0;
      }
      virtual void updateProps();
      virtual void adoptListing(const ResourceMetaDataResult& own,
                        const vector<const ResourceMetaDataResult*>& below);
      virtual TProperty* updateProperty(const string& name, const string& value);
      virtual bool putProperty(TProperty* prop);
      virtual bool deleteProperties();
      virtual void flushPropertyCache();
      virtual void orbitalPoint(int point);
      virtual int orbitalPoint() const;
      virtual bool hasPointOrbitals();
      virtual bool orbitalsAtSomePointsOnly();
      int tsOnlyIrcOrbitals();
      int computeTsOnlyIrcOrbitals();
      virtual bool pointHasOrbitals(int point);

      virtual bool fragment(Fragment* frag);
      virtual Fragment* fragment() const;
      virtual bool getFragment(Fragment &frag);
      virtual Fragment* getFragmentStep(int step=-1);
      virtual Fragment* getFragmentStep(int step, PropertyDoc& doc);
      virtual bool getFragmentStep(Fragment *frag,int step=-1);
      virtual long getFragmentModifiedDate() const;

      virtual EcceURL getURL() const;

      virtual bool fetchStoredFile(const string& name, const string& localPath);
      virtual bool storeFile(const string& name, const string& localPath);
      virtual bool removeStoredFile(const string& name);

      virtual bool isReadOnly() const;

      virtual bool promptBeforeSave(Fragment *frag, string& msg, string& title);

      // TaskJob virtuals
      virtual bool resetForRerun(const ResourceDescriptor::RUNSTATE&
                                 tostate = ResourceDescriptor::STATE_ILLEGAL);

      // IPropCalculation framework
      static bool canOpen(const EcceURL& url);
      static IPropCalculation *open(const EcceURL& url);
      static string inputMasks();

  protected:
      PropertyTask();

      vector<string> p_names;

      // True for a task whose trajectory frames are drawn in the compact
      // cell (MD): loadStep then makes the molecules whole.
      virtual bool wrapsStepsIntoCell() const { return false; }

  private:
      bool loadStep(Fragment *frag, int step);
      bool loadStep(Fragment *frag, int step, PropertyDoc& doc);
      bool getPropVector(PropVector* property, PropertyDoc& doc);
      bool getPropVecString(PropVecString* property , PropertyDoc&  doc);
      bool getPropTable(PropTable* property, PropertyDoc& doc);
      bool getPropVecTable(PropVecTable* property, PropertyDoc&  doc);
      bool getPropVecGrid(PropVecGrid* property, string name);
      bool getPropTSVecTable(PropTSVecTable* property, PropertyDoc& doc);
      bool getPropTSTable(PropTSTable* property, PropertyDoc& doc);
      bool getPropTSVecString(PropTSVecString* property, PropertyDoc& doc);
      bool getPropValue(PropValue* property, PropertyDoc& doc);
      bool getPropString(PropString* property, PropertyDoc& doc);
      bool getPropTSVector(PropTSVector* property, PropertyDoc& doc);
      bool getPropTSVecVector(PropTSVecVector* property, PropertyDoc& doc);

      bool updatePropVector(PropVector* property, PropertyDoc& doc);
      bool updatePropVecString(PropVecString* property , PropertyDoc&  doc);
      bool updatePropTable(PropTable* property, PropertyDoc& doc);
      bool updatePropVecTable(PropVecTable* property, PropertyDoc&  doc);
      bool updatePropVecGrid(PropVecGrid* property, EcceURL fileUrl);
      bool updatePropTSVecTable(PropTSVecTable* property, PropertyDoc& doc);
      bool updatePropTSTable(PropTSTable* property, PropertyDoc& doc);
      bool updatePropTSVecString(PropTSVecString* property, PropertyDoc& doc);
      bool updatePropValue(PropValue* property, PropertyDoc& doc);
      bool updatePropString(PropString* property, PropertyDoc& doc);
      bool updatePropTSVector(PropTSVector* property, PropertyDoc& doc);
      bool updatePropTSVecVector(PropTSVecVector* property, PropertyDoc& doc);


      void parseValues(char* values, vector<double>& valVec);
      void parseValues(char* values, vector<string>& valVec);
      char* getPropertyDoc(const string& name) ;
      bool initializeXmlUtils();
      TProperty* getTProperty (const string& name);
      void putTProperty (const string& name, TProperty* property);
      bool isOutputFileProp(const string& propName);

      map<string, TProperty*, less<string> > p_properties;

      TProperty* getStoredProperty(const string& name);
      TProperty* pointOrbitalProperty(const string& name, bool& hide);
      int orbitalTable(int point);
      int p_orbitalPoint = -1;
      // tsOnlyIrcOrbitals() answer, kept until the cache is flushed or one of
      // the properties it reads changes (it is asked on every getProperty).
      bool p_tsOnlyKnown = false;
      int p_tsOnly = -1;
      // Built from the per-point tables, "<key>@<point>"; kept until the
      // cache is flushed, since panels hold the pointers they were given.
      map<string, TProperty*> p_pointProps;
      // The listing storedPropertyNames() keeps for a finished calculation on
      // a server, and the state it was taken in.
      void keepStoredNames(const std::set<string>& names);
      std::set<string> p_storedNames;
      string p_storedNamesState;
};

#endif /* PROPERTY_TASK */
