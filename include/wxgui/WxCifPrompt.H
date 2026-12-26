#ifndef _WXCIFPROMPT_H_
#define _WXCIFPROMPT_H_

#include <string>
#include <vector>

#include "wx/dialog.h"

#include "tdat/CifIO.H"

class wxChoice;
class wxPanel;

/**
 * What a small-molecule CIF leaves open, asked once when it is imported
 * (#595): which disorder group to keep, which ordered cell to
 * build and which oxygen atoms to complete with hydrogens.
 */
class WxCifPrompt : public wxDialog
{
public:
  WxCifPrompt(wxWindow *parent, const std::string& cif,
              const CifIO::Choices& choices);

  /// The answers, as CifIO::read takes them.
  std::string options() const;

  /**
   * Asks only when the file has something to choose.  Returns false when the
   * user cancels.  A Builder script gets no window: ECCE_CIF_OPTIONS holds
   * the answers, or the defaults apply.
   */
  static bool askIfNeeded(wxWindow *parent, std::istream& cif,
                          std::string& options);

private:
  std::string disorderOption() const;
  std::string structureOptions() const;  // disorder group and ordered cell
  void fillHydrogens();                  // the questions for p_choices.bare
  void structureChanged();

  std::string            p_cif;
  CifIO::Choices         p_choices;
  std::vector<wxChoice*> p_groups;       // one per assembly with a choice
  std::vector<size_t>    p_assembly;     // its index in p_choices
  wxChoice              *p_order = nullptr;   // ordered cells, when there are any
  wxPanel               *p_hydrogens = nullptr;
  std::vector<wxChoice*> p_bare;         // one per entry of p_choices.bare
};

#endif
