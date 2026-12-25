#ifndef ISOTOPEPANEL__H
#define ISOTOPEPANEL__H

#include <string>
#include <vector>
#include "VizPropertyPanel.H"
#include "util/RateRun.H"

class SGFragment;
class wxChoice;
class wxListCtrl;
class wxSpinCtrl;
class wxTextCtrl;
class XYPlotCanvas;

class OptionsFold;

/**
 * Isotope pattern (mass spectrum) of the formula of the structure shown, or
 * of a formula typed in.  The numbers are those of `ecce-isotopes`; the panel
 * draws sticks or peaks of a chosen width, lists them, and exports .csv/.png.
 * Needs no calculation result.
 */
class IsotopePanel : public VizPropertyPanel
{
   DECLARE_DYNAMIC_CLASS(IsotopePanel)

   public:
      IsotopePanel();
      IsotopePanel(IPropCalculation *calculation,
            wxWindow *parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="Isotope Pattern");
      virtual bool Create(IPropCalculation *calculation,
            wxWindow *parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="Isotope Pattern");
      virtual ~IsotopePanel();

      virtual bool drawsInViewer() const { return false; }
      virtual void refresh();

      /** Formula as the structure gives it (Hill order); empty without atoms. */
      wxString structureFormula(int *charge = nullptr) const;
      void setFormula(const wxString& formula);
      wxString formula() const;
      void setAdduct(const wxString& adduct);
      void setCharge(int charge);
      void setWidth(double fwhm);
      /** The sentences under the controls. */
      wxString text() const { return p_textValue; }
      const IsotopeResult& result() const { return p_result; }
      bool exportCsv(const wxString& path);
      bool exportPng(const wxString& path, int width = 1000, int height = 700);
      /** Computes and draws; called by every control. */
      void update();
      /** isotope type F | charge N | from | csv FILE | state; "type" is typing
          without Enter. */
      std::string scriptCommand(const std::vector<std::string>& w);

   protected:
      void OnEdit(wxCommandEvent& event);
      void OnFromStructure(wxCommandEvent& event);
      void OnExportCsv(wxCommandEvent& event);
      void OnExportPng(wxCommandEvent& event);

   private:
      SGFragment *fragment() const;
      void draw();
      void fillTable();
      void noFile();
      wxTextCtrl *p_formula, *p_resolution, *p_width, *p_message;
      wxSpinCtrl *p_charge;
      wxChoice *p_adduct, *p_show;
    OptionsFold *p_options = nullptr;
      XYPlotCanvas *p_canvas;
      wxListCtrl *p_list;
      IsotopeResult p_result;
      wxString p_textValue;
      bool p_edited;          // the formula was typed: the structure no longer replaces it
      int p_structureAtoms;   // atom count the formula was taken at
};

#endif
