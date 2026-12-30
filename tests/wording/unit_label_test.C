// #1219: unit names on screen use the standard symbols (kJ/mol, Å, nm²),
// whatever name the converters and unit families store.
#include <cstdio>
#include <string>

#include "util/UnitDisplay.H"

static int failures = 0;

static void expect(const std::string& stored, const std::string& shown)
{
  const std::string got = unitLabel(stored);
  if (got != shown) {
    std::fprintf(stderr, "unitLabel(\"%s\") = \"%s\", want \"%s\"\n",
                 stored.c_str(), got.c_str(), shown.c_str());
    failures++;
  }
}

int main()
{
  expect("kJoule/Mole", "kJ/mol");
  expect("kJoule/Mol", "kJ/mol");
  expect("(kJoule/Mole)/(nm**2)", "(kJ/mol)/nm²");
  expect("(kJoule/Mole)/(Radian**2)", "(kJ/mol)/rad²");
  expect("(kcal/Mole)/(Angstrom**2)", "(kcal/mol)/Å²");
  expect("(kJoule/Mole)/ps", "(kJ/mol)/ps");
  expect("N/m**2", "N/m²");
  expect("m**2/N", "m²/N");
  expect("Radian", "rad");
  expect("Degree", "°");
  expect("Atm", "atm");
  expect("Kelvin", "K");
  expect("Angstrom", "Å");
  return failures == 0 ? 0 : 1;
}
