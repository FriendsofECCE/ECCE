// The one per-user energy unit shared by the energy plots and tables.
#ifndef ENERGYUNITPREF_HH
#define ENERGYUNITPREF_HH

#include <functional>
#include <utility>
#include <vector>
#include <wx/string.h>
#include <wx/weakref.h>
#include <wx/window.h>
#include "util/EnergyUnitChoice.H"
#include "wxgui/ewxConfig.H"

namespace EnergyUnitPref {

typedef EnergyUnitChoice::Unit Unit;

inline const char *file() { return "wxbuilder.ini"; }
inline const char *key() { return "Display/EnergyUnit"; }

inline Unit get()
{
  wxString s;
  Unit u = EnergyUnitChoice::DEFAULT_UNIT;
  if (ewxConfig::getConfig(file())->Read(key(), &s))
    EnergyUnitChoice::parse(s.ToStdString(), u);
  return u;
}

typedef std::vector<std::pair<wxWeakRef<wxWindow>, std::function<void()> > > Followers;
inline Followers& followers()
{
  static Followers f;
  return f;
}

// redraw is called at every change for as long as the window lives.
inline void follow(wxWindow *w, std::function<void()> redraw)
{
  followers().push_back(std::make_pair(wxWeakRef<wxWindow>(w), redraw));
}

// Stores the choice and redraws every follower, the caller's panel too.
inline void set(Unit u)
{
  ewxConfig *c = ewxConfig::getConfig(file());
  c->Write(key(), wxString(EnergyUnitChoice::name(u)));
  c->Flush();
  // A copy: a redraw may open or close a panel.
  const Followers all = followers();
  for (const auto& f : all)
    if (f.first && !f.first->IsBeingDeleted()) f.second();
  Followers alive;
  for (const auto& f : followers())
    if (f.first) alive.push_back(f);
  followers().swap(alive);
}

// The unit a panel's own choice shows, and the choice set to the stored one.
template <class Choice> Unit selected(const Choice *ch)
{
  const std::vector<Unit> all = EnergyUnitChoice::choices();
  const int at = ch->GetSelection();
  return at < 0 || at >= (int)all.size() ? get() : all[at];
}

template <class Choice> void select(Choice *ch)
{
  const std::vector<Unit> all = EnergyUnitChoice::choices();
  const Unit want = get();
  for (size_t i = 0; i < all.size(); i++)
    if (all[i] == want) ch->SetSelection((int)i);
}

// The size is set again since the items changed.
template <class Choice> void fill(Choice *ch)
{
  ch->Clear();
  for (Unit u : EnergyUnitChoice::choices()) ch->Append(EnergyUnitChoice::name(u));
  select(ch);
  ch->SetMinSize(ch->GetBestSize());
}

}

#endif
