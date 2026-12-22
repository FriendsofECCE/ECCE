#ifndef DENSITYFITTING_HH
#define DENSITYFITTING_HH

#include <string>

#include "tdat/GUIValues.H"

/**
 * What a method name gets when the calculation used ECCE-QM's density
 * fitting (#1472), "" otherwise.  Fitted and exact total energies differ by
 * up to 0.4 mEh per atom, so the two must not meet in one energy difference:
 * with this in the name, every place that compares methods sees them as two.
 * No stored setting (older or imported calculations) means exact integrals.
 */
inline std::string densityFittingNote(GUIValues *gui)
{
  GUIValue *v = gui ? gui->get("ES.Theory.ECCEQM.DensityFitting") : 0;
  const std::string s = v ? v->getValueAsString() : "";
  return s == "1" || s == "true" || s == "TRUE" ? " (density fitting)" : "";
}

#endif
