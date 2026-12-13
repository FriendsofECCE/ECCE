///////////////////////////////////////////////////////////////////////////////
// HEADER FILENAME: GUIValues.H
//
//
// CLASS SYNOPSIS:
//    Class GUIValues contains data associated with gui detail options.
//
// DESCRIPTION:
//
///////////////////////////////////////////////////////////////////////////////
#ifndef GUIVALUES_HH
#define GUIVALUES_HH

#include <iostream>
using std::istream;
using std::ostream;

#include <string>
#include <map>

  using std::string;
  using std::map;
  using std::less;

/*
 * Structure to hold info about a single details option.  
 * The value is private so that we can later make a union of types
 * rather than having to translate in and out of string all the time
 * and not have to change the public interface.
 *
 * The two flags decide whether dumpKeyVals() puts the key into a generated
 * input file, so leaving them uninitialised let indeterminate memory decide
 * what a code is asked to compute.  A value made here rather than read back
 * from a dialog's dump is one some code set on purpose, so it is exported.
 */
class GUIValue
{
public:
  string m_key;
  string m_type;
  string m_units;
  bool   m_sensitive = true;
  bool   m_write = true;
  // Set by a script's `detail`: a dialog's later batch (its defaults, sent
  // asynchronously) must not replace an explicit setting.  Not serialised.
  bool   m_pinned = false;

  void   setValue(const string& value);
  void   setValue(int value);
  void   setValue(double value);

  string getValueAsString() const;
  int    getValueAsInt() const;
  double getValueAsDouble() const;

private:
  string p_value;
};


// "string", not "const string" -- see DavPropCache.H for why: std::map
// already makes keys const internally, and the explicit const here is
// redundant at best, iterator-type-breaking on newer libc++ at worst.
class GUIValues : public map<string, GUIValue*, less<string> >
{
public:
  GUIValues();
  GUIValues(const GUIValues& rhs);
  virtual ~GUIValues();

  GUIValues& operator=(const GUIValues& rhs);
  GUIValues& operator=(const string& data);
  GUIValues& operator+=(const string& data);
  GUIValues& operator+=(const char* data);
  int operator==(const GUIValues& rhs) const;
  int operator!=(const GUIValues& rhs) const;

  void set(const string& key, GUIValue* option);
  GUIValue *get(const string& key) const;
  bool append(const char* data);

  void clear();  // deletes and clears
  void deletePrefix(const string& prefix);  // deletes keys with prefix

  /*
   * Reads from stream in format
   *   key: value 1/0 1/0
   * where 1/0 means 1 or 0 (true or false).
   * the first is the sensitive flag, the second is the write flag.
   * returns how many were read.
   */
  int load(istream& inputsrc);

  // Dumps entire map with each entry as specified above.
  void dump(ostream& outputdest) const;

  // Dumps those key/values objects needed to generate an input file
  void dumpKeyVals(ostream& outputdest) const;

  // Searches for prefix in GUIValues keys.
  bool containsKeyPrefix(const string& prefix) const;

  string toString() const;

  // True when load() rewrote a memory size saved in a pre-GB unit, so the
  // caller knows the stored calculation (and its input deck) is stale.
  bool convertedLegacyUnits() const { return p_convertedLegacyUnits; }

private:
  bool p_convertedLegacyUnits;
}; 


#endif 
