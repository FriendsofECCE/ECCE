#include "util/UnitDisplay.H"

#include <cstdio>

using std::string;

static void replaceAll(string& s, const string& from, const string& to)
{
  for (size_t p = s.find(from); p != string::npos; p = s.find(from, p + to.size()))
    s.replace(p, from.size(), to);
}

string unitLabel(const string& units)
{
  string s = units;
  replaceAll(s, "kJoule/Mole", "kJ/mol");
  replaceAll(s, "kJoule/Mol", "kJ/mol");
  replaceAll(s, "kcal/Mole", "kcal/mol");
  // Stored property units stay "Angstrom"; only the label gets the Angstrom sign.
  replaceAll(s, "Angstroms", "\u00c5");
  replaceAll(s, "Angstrom", "\u00c5");
  replaceAll(s, "Radian", "rad");
  replaceAll(s, "**2", "\u00b2");
  replaceAll(s, "**3", "\u00b3");
  // "(nm²)" -> "nm²": a single unit with a power needs no parentheses.
  for (const string pw : {"\u00b2)", "\u00b3)"}) {
    for (size_t e = s.find(pw); e != string::npos; e = s.find(pw, e + 1)) {
      const size_t b = s.rfind('(', e);
      if (b == string::npos || s.find_first_of("/() *", b + 1) < e) continue;
      s.erase(e + pw.size() - 1, 1);
      s.erase(b, 1);
    }
  }
  if (s == "Kelvin") s = "K";
  else if (s == "Degree" || s == "Degrees") s = "\u00b0";
  else if (s == "Atm") s = "atm";
  else if (s == "Bar") s = "bar";
  else if (s == "kg/m^3") s = "kg/m\u00b3";
  else if (s == "nm^3") s = "nm\u00b3";
  else if (s == "NA") s = "";
  return s;
}


string valueLabel(double value, int decimals, bool keepZeros)
{
  char buf[64];
  snprintf(buf, sizeof buf, "%.*f", decimals, value);
  string s = buf;
  const size_t dot = s.find('.');
  if (dot == string::npos || keepZeros) return s;
  size_t end = s.size();
  while (end > dot + 2 && s[end - 1] == '0') --end;
  return s.substr(0, end);
}
