// The one per-user treatment of low frequencies in every Gibbs energy shown.
#ifndef GIBBSTREATMENTPREF_HH
#define GIBBSTREATMENTPREF_HH

#include <functional>
#include <string>
#include <utility>
#include <vector>
#include <wx/string.h>
#include <wx/weakref.h>
#include <wx/window.h>
#include "util/ThermoRun.H"
#include "wxgui/ewxConfig.H"

namespace GibbsTreatmentPref {

inline const char *file() { return "wxbuilder.ini"; }
inline const char *key() { return "Display/GibbsTreatment"; }

// The ecce-thermo name; the default when nothing, or nothing known, is stored.
inline std::string get()
{
  wxString s;
  if (ewxConfig::getConfig(file())->Read(key(), &s) &&
      thermoTreatmentIndex(s.ToStdString()) >= 0)
    return s.ToStdString();
  return THERMO_DEFAULT_TREATMENT;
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

// Stores the choice and redraws every follower, the caller's window too.
inline void set(const std::string& cli)
{
  if (thermoTreatmentIndex(cli) < 0) return;
  ewxConfig *c = ewxConfig::getConfig(file());
  c->Write(key(), wxString(cli));
  c->Flush();
  // A copy: a redraw may open or close a window.
  const Followers all = followers();
  for (const auto& f : all)
    if (f.first && !f.first->IsBeingDeleted()) f.second();
  Followers alive;
  for (const auto& f : followers())
    if (f.first) alive.push_back(f);
  followers().swap(alive);
}

// The treatment a window's own choice shows, and the choice set to the stored one.
template <class Choice> std::string selected(const Choice *ch)
{
  const int at = ch->GetSelection();
  return at < 0 || at >= (int)thermoTreatments().size() ? get()
                                                        : std::string(thermoTreatments()[at].cli);
}

template <class Choice> void select(Choice *ch)
{
  ch->SetSelection(thermoTreatmentIndex(get()));
}

template <class Choice> void fill(Choice *ch)
{
  ch->Clear();
  for (const ThermoTreatmentInfo& t : thermoTreatments())
    ch->Append(wxString::FromUTF8(t.label));
  select(ch);
}

}

#endif
