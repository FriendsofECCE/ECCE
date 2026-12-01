#include <iostream>
  using std::ends;
  using std::flush;

#include <strstream>
  using std::istrstream;
  using std::ostrstream;

#include <stdio.h>
#include <string.h>
#include <vector>
using std::vector;

#include "util/ErrMsg.H"
#include "tdat/GUIValues.H"


//-----------------------------------------------------------------------------
//                               Class GUIValue
//-----------------------------------------------------------------------------

void GUIValue::setValue(const string& value)
{
  p_value = value;
}

void GUIValue::setValue(int value)
{
  char buf[12];
  sprintf(buf,"%d",value);
  p_value = buf;
}

void GUIValue::setValue(double value)
{
  char buf[32];
  sprintf(buf,"%lf",value);
  p_value = buf;
}

string GUIValue::getValueAsString() const
{
  return p_value;
}

int GUIValue::getValueAsInt() const
{
  char *tail;
  return (int) strtol(p_value.c_str(),&tail,10);
}

double GUIValue::getValueAsDouble() const
{
  char *tail;
  return strtod(p_value.c_str(),&tail);
}







//-----------------------------------------------------------------------------
//                               Class GUIValues
//-----------------------------------------------------------------------------

//////////////////////////////////////////////////////////////////////////////
// Constructor
//////////////////////////////////////////////////////////////////////////////
GUIValues::GUIValues()
  : p_convertedLegacyUnits(false)
{
}

//////////////////////////////////////////////////////////////////////////////
// Copy Constructor
//////////////////////////////////////////////////////////////////////////////
GUIValues::GUIValues(const GUIValues& rhs)
  : p_convertedLegacyUnits(false)
{
  *this = rhs;
}

//////////////////////////////////////////////////////////////////////////////
// Destructor
//////////////////////////////////////////////////////////////////////////////
GUIValues::~GUIValues()
{
  clear();
}


//////////////////////////////////////////////////////////////////////////////
// operator=
//   Assignment with deep copy of map contents.
//////////////////////////////////////////////////////////////////////////////
GUIValues& GUIValues::operator=(const GUIValues& rhs)
{
  if (this != &rhs) {
    p_convertedLegacyUnits = rhs.p_convertedLegacyUnits;
    GUIValue* guival;
    GUIValues::const_iterator it;
    for (it=rhs.begin(); it!=rhs.end(); it++) {
      guival = new GUIValue(*(*it).second);
      GUIValues::value_type v((*it).first, guival);
      insert(v);
    }
  }
  return *this;
}

//////////////////////////////////////////////////////////////////////////////
// operator=
//   Assignment from string.  This clears any existing data and
//   effectively loads (parses) data from the string.  See load().
//////////////////////////////////////////////////////////////////////////////
GUIValues& GUIValues::operator=(const string& rhs)
{
  clear();
  p_convertedLegacyUnits = false;
  istrstream buf(rhs.c_str());
  load(buf);
  return *this;
}

//////////////////////////////////////////////////////////////////////////////
// operator+=
//   Add new element(s) from string.  Does not clear any existing data but
//   is otherwise equivalent to operator=.  See load().
//////////////////////////////////////////////////////////////////////////////
GUIValues& GUIValues::operator+=(const string& rhs)
{
  istrstream buf(rhs.c_str());
  load(buf);
  return *this;
}

GUIValues& GUIValues::operator+=(const char* rhs)
{
  istrstream buf(rhs);
  load(buf);
  return *this;
}

bool GUIValues::append(const char* rhs)
{
  istrstream buf(rhs);
  return load(buf) > 0;
}

//////////////////////////////////////////////////////////////////////////////
// operator==
//   true if they are the same object.
//////////////////////////////////////////////////////////////////////////////
int GUIValues::operator==(const GUIValues& rhs) const
{
  return this==&rhs;
}

//////////////////////////////////////////////////////////////////////////////
// operator!=
//   true if they are not the same object.
//////////////////////////////////////////////////////////////////////////////
int GUIValues::operator!=(const GUIValues& rhs) const
{
  return this!=&rhs;
}

void GUIValues::clear()
{
  // erase(it) invalidates it, so it must be reseated from erase's return
  // value rather than incremented afterward (the old for-loop's it++
  // incremented an already-dangling iterator -- undefined behavior that
  // crashed intermittently depending on heap state).
  GUIValues::iterator it = begin();
  while (it != end()) {
    // have to delete pointer
    delete (*it).second;
    it = erase(it);
  }
}

void GUIValues::deletePrefix(const string& prefix)
{
  // Same erase-invalidates-iterator hazard as clear() above.
  GUIValues::iterator it = begin();
  while (it != end()) {
    if ((*it).first.find(prefix) == 0) {
      delete (*it).second;
      it = erase(it);
    } else {
      ++it;
    }
  }
}


//////////////////////////////////////////////////////////////////////////////
// set()
//  Insert object into map.  If the key already exists, clean up the old
//  object.
//////////////////////////////////////////////////////////////////////////////
void GUIValues::set(const string& key, GUIValue *option)
{
  GUIValues::iterator it;
  it = find(key);
  if (it != end()) {
    // have to delete pointer
    delete (*it).second;
    erase(it);
  }

  GUIValues::value_type v(key, option);
  insert(v);
}


//////////////////////////////////////////////////////////////////////////////
// get()
//  Returns the object specified by key or NULL if not found.  This is
//  the same as doing a find on the map - just a little easier to use.
//////////////////////////////////////////////////////////////////////////////
GUIValue *GUIValues::get(const string& key) const
{
  GUIValue *ret = NULL;
  GUIValues::const_iterator it;
  it = find(key);
  if (it != end()) {
    ret = (*it).second;
  }
  return ret;
}

//////////////////////////////////////////////////////////////////////////////
// convertLegacyMemoryUnit()
//   Every dialog's memory field is entered in GB now, and every generator
//   reads the bare number as GB: dumpKeyVals() does not pass the unit on.
//   A calculation saved before that change still stores Megawords or
//   Megabytes, so 1800 Megawords became %Mem=1800GB.  Every stored value
//   passes through load(), so convert here, for the dialogs and the
//   generators alike.  The fields are integer spin controls: round to the
//   nearest GB, but never turn a nonzero setting into 0.
//////////////////////////////////////////////////////////////////////////////
static bool convertLegacyMemoryUnit(GUIValue& obj)
{
  static const string suffix = ".MemorySize";
  if (obj.m_key.size() < suffix.size() ||
      obj.m_key.compare(obj.m_key.size() - suffix.size(), suffix.size(),
                        suffix) != 0)
    return false;

  // Keep a qualifier such as " / core": it says what the number is per,
  // not what it is measured in.
  string unit = obj.m_units;
  string qualifier;
  string::size_type slash = unit.find(" / ");
  if (slash != string::npos) {
    qualifier = unit.substr(slash);
    unit = unit.substr(0, slash);
  }

  double perGB;
  if (unit == "Megawords")
    perGB = 125.0;     // 8-byte words, the factor ai.gamess-uk uses back
  else if (unit == "Megabytes")
    perGB = 1000.0;    // the factor ai.orca uses for %maxcore
  else
    return false;

  if (obj.getValueAsString().empty()) {
    obj.m_units = "Gigabytes" + qualifier;
    return true;
  }
  double gb = obj.getValueAsDouble() / perGB;
  int rounded = (int)(gb + 0.5);
  if (gb > 0.0 && rounded < 1) rounded = 1;
  obj.setValue(rounded);
  obj.m_units = "Gigabytes" + qualifier;
  return true;
}

//////////////////////////////////////////////////////////////////////////////
// load()
//   Reads from stream in format
//     key: value 1/0 1/0
//        where 1/0 means 1 or 0 (true or false).
//     the first is the sensitive flag, the second is the write  flag.
//     returns how many were read.
//  Comment lines beginning with # are safely ignored.
//////////////////////////////////////////////////////////////////////////////
int GUIValues::load(istream& inputsrc)
{
  int ret = 0;
  bool comment = false;
  char *cptr = NULL;
  GUIValue obj;
  // calculation URLs (QST picks) run well past 120 characters
  string rawLine;
  while (std::getline(inputsrc, rawLine)) {
    vector<char> bufv(rawLine.begin(), rawLine.end());
    bufv.push_back('\0');
    char* buf = &bufv[0];
    vector<char> bufdupv(bufv.size());
    char* bufdup = &bufdupv[0];
    if (strlen(buf) == 0) continue; 

    // skip comment lines - can't use strtok
    comment = false;
    cptr = buf;
    while (*cptr != '\0') {
      if (*cptr == ' ' ||  *cptr == '\t') {
        ;
      } else if (*cptr == '#') {
        comment = true;
        break;
      } else {
        break;
      }
      cptr++;
    }
    if (comment) continue;

    // Ok now process the line.
    // Used to use strtok but that didn't handle empty fields "||" so
    // now use strchr and keep track of my own pointers.
    cptr = buf;
    strcpy(bufdup, buf);

    char* nptr = strchr(cptr, '|');
    if (nptr == NULL) {
      string msg = "GUIValues: malformed line parsing key--1st field (";
      msg += bufdup;
      msg += ")";
      EE_RT_ASSERT(false, EE_WARNING, msg);
      continue;
    }
    *nptr = '\0';
    obj.m_key = cptr;

    cptr = nptr + 1;
    nptr = strchr(cptr, '|');
    if (nptr == NULL) {
      string msg = "GUIValues: malformed line parsing value--2nd field (";
      msg += bufdup;
      msg += ")";
      EE_RT_ASSERT(false, EE_WARNING, msg);
      continue;
    }
    *nptr = '\0';
    obj.setValue(cptr);

    cptr = nptr + 1;
    nptr = strchr(cptr, '|');
    if (nptr == NULL) {
      string msg = "GUIValues: malformed line parsing units--3rd field (";
      msg += bufdup;
      msg += ")";
      EE_RT_ASSERT(false, EE_WARNING, msg);
      continue;
    }
    *nptr = '\0';
    obj.m_units = cptr;

    cptr = nptr + 1;
    nptr = strchr(cptr, '|');
    if (nptr == NULL) {
      string msg = "GUIValues: malformed line parsing sensitivity-4th field (";
      msg += bufdup;
      msg += ")";
      EE_RT_ASSERT(false, EE_WARNING, msg);
      continue;
    }
    *nptr = '\0';
    obj.m_sensitive = (*cptr == '1' ? true : false);

    cptr = nptr + 1;
    nptr = strchr(cptr, '|');
    if (cptr == NULL) {
      string msg = "GUIValues: malformed line parsing write flag-5th field (";
      msg += bufdup;
      msg += ")";
      EE_RT_ASSERT(false, EE_WARNING, msg);
      continue;
    }
    if (nptr != NULL)
      *nptr = '\0';
    obj.m_write = (*cptr == '1' ? true : false);

    obj.m_type = "unknown";
    if (nptr != NULL) {
      cptr = nptr + 1;
      if (cptr != NULL)
        obj.m_type = cptr;
    }

    if (convertLegacyMemoryUnit(obj)) p_convertedLegacyUnits = true;

    GUIValue *held = get(obj.m_key);
    if (held && held->m_pinned) {
      if (held->getValueAsString() != obj.getValueAsString()) {
        string msg = "GUIValues: the dialog sent " + obj.m_key + "=" +
                     obj.getValueAsString() + " but the scripted value " +
                     held->getValueAsString() + " is kept";
        EE_RT_ASSERT(false, EE_WARNING, msg);
      }
      continue;
    }
    set(obj.m_key,new GUIValue(obj));
    ret++;
  }
  return ret;
}

string GUIValues::toString() const
{
  string ret;
  ostrstream os;
  dump(os);
  os << ends;
  ret = os.str();
  return ret;
}

//////////////////////////////////////////////////////////////////////////////
// containsKeyPrefix()
//   Determines if the given prefix exists for any of the keys.  Used to set
//   senstivity of "Details..." buttons in calc editors.
//////////////////////////////////////////////////////////////////////////////
bool GUIValues::containsKeyPrefix(const string& prefix) const
{
  GUIValues::const_iterator it;
  for (it=begin(); it!=end() && (*it).first.find(prefix)!=0; it++);

  return (it != end());
}

//////////////////////////////////////////////////////////////////////////////
// dump()
//   Dumps all keys to the stream.  See description of read for format.
//////////////////////////////////////////////////////////////////////////////
void GUIValues::dump(ostream& outputdest) const
{
  GUIValues::const_iterator it;
  GUIValue *obj;
  for (it=begin(); it!=end(); it++) {
    obj = (*it).second;
    outputdest << obj->m_key << "|";
    outputdest << obj->getValueAsString() << "|";
    outputdest << obj->m_units << "|";
    outputdest << obj->m_sensitive << "|";
    outputdest << obj->m_write << "|";
    outputdest << obj->m_type << endl << flush;
  }
}

//////////////////////////////////////////////////////////////////////////////
// dumpKeyVals()
//   Dumps those keys and values where the sensitive and write flags are true.
//   This is used to generate a code input file.
//////////////////////////////////////////////////////////////////////////////
void GUIValues::dumpKeyVals(ostream& outputdest) const
{
  GUIValues::const_iterator it;
  GUIValue *obj;
  for (it=begin(); it!=end(); it++) {
    obj = (*it).second;
    if (obj->m_sensitive && obj->m_write) {
      outputdest << obj->m_key << ": ";
      outputdest << obj->getValueAsString() << endl << flush;
    }
  }
}

