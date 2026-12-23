// The one per-user energy unit setting shared by every energy plot and table.
#ifndef ENERGYUNITPREF_HH
#define ENERGYUNITPREF_HH

#include <wx/string.h>
#include "util/EnergyUnitChoice.H"
#include "wxgui/ewxConfig.H"

namespace EnergyUnitPref {

inline const char *file() { return "wxbuilder.ini"; }
inline const char *key() { return "Display/EnergyUnit"; }

// The stored choice, or the panel's own default when none was ever made
// (the default itself is the maintainer's to change).
inline EnergyUnitChoice::Unit get(EnergyUnitChoice::Unit panelDefault)
{
  wxString s;
  EnergyUnitChoice::Unit u = panelDefault;
  if (ewxConfig::getConfig(file())->Read(key(), &s))
    EnergyUnitChoice::parse(s.ToStdString(), u);
  return u;
}

inline void set(EnergyUnitChoice::Unit u)
{
  ewxConfig *c = ewxConfig::getConfig(file());
  c->Write(key(), wxString(EnergyUnitChoice::name(u)));
  c->Flush();
}

// Fills a choice with the units a panel offers and selects the shared one
// (a relative panel under "Hartree" selects its default).  The size is set
// again since the items changed.
template <class Choice>
void fill(Choice *ch, const std::vector<EnergyUnitChoice::Unit>& offered,
          EnergyUnitChoice::Unit panelDefault)
{
  ch->Clear();
  for (auto u : offered) ch->Append(EnergyUnitChoice::name(u));
  EnergyUnitChoice::Unit want = get(panelDefault);
  bool offeredWant = false;
  for (auto u : offered) offeredWant = offeredWant || u == want;
  if (!offeredWant) want = panelDefault;
  int at = 0;
  for (size_t i = 0; i < offered.size(); i++)
    if (offered[i] == want) at = (int)i;
  ch->SetSelection(at);
  ch->SetMinSize(ch->GetBestSize());
}

}

#endif
