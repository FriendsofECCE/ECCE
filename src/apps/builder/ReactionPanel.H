#ifndef REACTIONPANEL__H
#define REACTIONPANEL__H

#include <string>
#include <vector>
#include <wx/string.h>
#include "PropertyPanel.H"
#include "util/EnergyUnitChoice.H"
#include "tdat/ReactionEnergies.H"

class wxChoice;
class wxGrid;
class wxStaticText;
class XYPlotCanvas;

/**
 * Reaction Energies (#419): for a transition-state job (QST, NEB-TS) the
 * barrier and reaction energy from its own final energy and those of the
 * reactant and product calculations it refers to.  A table, a three-level
 * diagram and Export .csv; settings that differ between the three give no energies, only the reason.
 */
class ReactionPanel : public PropertyPanel
{
   DECLARE_DYNAMIC_CLASS(ReactionPanel)

   public:
      ReactionPanel();
      ReactionPanel(IPropCalculation *calculation,
            wxWindow *parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="ReactionPanel");
      virtual bool Create(IPropCalculation *calculation,
            wxWindow *parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="ReactionPanel");
      virtual ~ReactionPanel();

      /** Only for a job that searches from two ends. */
      virtual bool isRelevant(IPropCalculation *propCalc) const;
      virtual int minimumHeight() const { return 380; }
      virtual int openingHeight() const { return 460; }

      const RxnResult& result() const { return p_result; }

      /** The table as CSV; false if the file cannot be written. */
      bool exportCsv(const wxString& path, EnergyUnitChoice::Unit unit);

   protected:
      void fill();
      void OnChange(wxCommandEvent& event);
      void OnExport(wxCommandEvent& event);

   private:
      /** p_result from the states, G with the shared treatment. */
      void analyse();
      RxnResult p_result;
      RxnState p_states[3];
      std::vector<std::string> p_urls;
      wxChoice *p_unit;
      wxChoice *p_quantity;
      wxStaticText *p_text;
      wxString p_message;
      XYPlotCanvas *p_plot;
      wxGrid *p_grid;
};

#endif
