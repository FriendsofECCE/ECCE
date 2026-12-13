// Driver for export_flags_test.py: see that file for what is being checked.

#include <iostream>
#include <sstream>
#include <string>

#include "tdat/GUIValues.H"

using std::string;

namespace {

// As DeckWriter does it: the keys a code's input generator is handed.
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

}  // namespace

int main()
{
  bool ok = true;

  // A GUIValue made in code and told nothing about the two export flags.
  {
    GUIValues g;
    GUIValue *v = new GUIValue();
    v->m_key = "ES.Runtype.Vina.BoxCenterX";
    v->m_type = "float_input";
    v->setValue("15.6");
    g.set(v->m_key, v);
    ok &= report("a value set in code reaches the deck",
                 deckKeys(g).find("ES.Runtype.Vina.BoxCenterX: 15.6")
                     != string::npos);
  }

  // The flags still mean what they say: a key the dialog wrote while its
  // field was disabled is held and not exported.
  {
    GUIValues g;
    GUIValue *v = new GUIValue();
    v->m_key = "ES.Runtype.Vina.BoxCenterY";
    v->m_type = "float_input";
    v->m_sensitive = false;
    v->setValue("53.4");
    g.set(v->m_key, v);
    const string out = deckKeys(g);
    ok &= report("a key marked not sensitive stays out of the deck",
                 out.find("ES.Runtype.Vina.BoxCenterY") == string::npos);
    ok &= report("and its value is still held",
                 g.get("ES.Runtype.Vina.BoxCenterY") != 0 &&
                 g.get("ES.Runtype.Vina.BoxCenterY")->getValueAsString()
                     == "53.4");
  }

  // A copy carries the flags, so a copied GUIValues generates the same deck.
  {
    GUIValues g;
    GUIValue *v = new GUIValue();
    v->m_key = "ES.Theory.Vina.Scoring";
    v->m_type = "menu_input";
    v->setValue("vinardo");
    g.set(v->m_key, v);
    GUIValues copy(g);
    ok &= report("a copied GUIValues generates the same deck",
                 deckKeys(copy) == deckKeys(g) &&
                 deckKeys(copy).find("ES.Theory.Vina.Scoring: vinardo")
                     != string::npos);
  }

  return ok ? 0 : 1;
}
