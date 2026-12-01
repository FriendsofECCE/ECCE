// Driver for pinned_test.py: a value set by script survives the dialog's
// default batch (#1366).  The batch arrives through append()/load(), which
// replaces the held object, so without the pin the script's value is gone.

#include <iostream>
#include <sstream>
#include <string>

#include "tdat/GUIValues.H"

using std::string;

namespace {

string deckKeys(const GUIValues& g)
{
  std::ostringstream os;
  g.dumpKeyVals(os);
  return os.str();
}

bool report(const char *what, bool ok)
{
  std::cout << (ok ? "ok   " : "FAIL ") << what << std::endl;
  return ok;
}

// key|value|units|sensitive|write|type, as the details dialog sends it.
const char *kBatch =
    "ES.Runtype.GeomOpt.MaximumStepsValue|20||1|1|integer_input\n";

GUIValue *scripted(GUIValues& g, const char *key, const char *val)
{
  GUIValue *v = new GUIValue();
  v->m_key = key;
  v->m_type = "integer_input";
  v->m_sensitive = true;
  v->m_write = true;
  v->m_pinned = true;
  v->setValue(val);
  g.set(v->m_key, v);
  return v;
}

}  // namespace

int main()
{
  bool ok = true;
  const char *key = "ES.Runtype.GeomOpt.MaximumStepsValue";

  // The script sets the value, then the dialog sends its default for the
  // same key: the script's value must stand.
  {
    GUIValues g;
    scripted(g, key, "77");
    g.append(kBatch);
    GUIValue *held = g.get(key);
    ok &= report("the scripted value survives the dialog's batch",
                 held && held->getValueAsString() == "77");
    ok &= report("and it is the value the deck is written from",
                 deckKeys(g).find(string(key) + ": 77") != string::npos);
  }

  // A key the script never touched still takes the dialog's value, or the
  // pin would freeze the whole dialog out.
  {
    GUIValues g;
    g.append(kBatch);
    GUIValue *held = g.get(key);
    ok &= report("an unpinned key still takes the dialog's value",
                 held && held->getValueAsString() == "20");
  }

  // A second batch does not revive the default either.
  {
    GUIValues g;
    scripted(g, key, "77");
    g.append(kBatch);
    g.append(kBatch);
    GUIValue *held = g.get(key);
    ok &= report("a repeated batch does not overwrite it",
                 held && held->getValueAsString() == "77");
  }

  std::cout << (ok ? "PASS" : "FAIL") << std::endl;
  return ok ? 0 : 1;
}
