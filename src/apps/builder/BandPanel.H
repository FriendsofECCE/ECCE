#ifndef BANDPANEL__H
#define BANDPANEL__H

#include <memory>
#include "PropertyPanel.H"
#include "util/BandPlot.H"

class wxStaticText;
class wxTextCtrl;
class XYPlotCanvas;

/**
 * Band structure of a crystal: energies against the path through the
 * Brillouin zone, the gap in words, an energy window, Export .csv/.png.
 * Reads BANDS, BANDPATH, EFERMI, BANDFILL and BANDGAP; knows no code.
 */
class BandPanel : public PropertyPanel
{
   DECLARE_DYNAMIC_CLASS(BandPanel)

   public:
      BandPanel();
      BandPanel(IPropCalculation *calculation,
            wxWindow *parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="BandPanel");
      virtual bool Create(IPropCalculation *calculation,
            wxWindow *parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="BandPanel");
      virtual ~BandPanel();

      int points() const { return p_band ? p_band->points() : 0; }
      int bands() const { return p_band ? p_band->bands() : 0; }
      /** The sentence above the plot. */
      wxString text() const;
      /** Energy window in eV relative to the plot's zero; hi <= lo: everything. */
      void setWindow(double lo, double hi);
      bool exportCsv(const wxString& path);
      bool exportPng(const wxString& path, int width = 1000, int height = 700);

   protected:
      void OnWindow(wxCommandEvent& event);
      void OnAll(wxCommandEvent& event);
      void OnExportCsv(wxCommandEvent& event);
      void OnExportPng(wxCommandEvent& event);

   private:
      void load();
      void draw(double lo, double hi);
      std::unique_ptr<BandPlot> p_band;
      XYPlotCanvas *p_canvas;
      wxStaticText *p_text;
      wxTextCtrl *p_from, *p_to;
};

#endif
