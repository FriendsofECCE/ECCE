#ifndef BANDPANEL__H
#define BANDPANEL__H

#include <memory>
#include <string>
#include <vector>
#include "PropertyPanel.H"
#include "util/BandPlot.H"

class wxStaticText;
class wxTextCtrl;
class XYPlotCanvas;

/**
 * Band structure of a crystal, with its density of states beside it on the
 * same energy axis (either alone is shown too): energies against the path through the
 * Brillouin zone, the gap in words, an energy window, Export .csv/.png.
 * Reads BANDS, BANDPATH, DOS, EFERMI, BANDFILL and BANDGAP; knows no code.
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
      /** Energies of the density of states, 0 without one. */
      /** Both spins are stored. */
      bool spinPolarized() const { return !p_dwBands.empty() || !p_dosDw.empty(); }
      int dosPoints() const { return (int)p_dosE.size(); }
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
      void wrapText();
      void drawDos(double lo, double hi);
      std::unique_ptr<BandPlot> p_band;
      XYPlotCanvas *p_canvas, *p_dosCanvas;
      //  Density of states as stored: energy, states per eV, states below.
      std::vector<double> p_dosE, p_dosD, p_dosN;
      //  Spin polarised runs: spin down beside the spin up of BANDS and the DOS parts
      //  of both spins; empty without spin.  p_dwBands is points x bands, as BANDS.
      std::vector<double> p_dwBands, p_dosUp, p_dosDw;
      int p_dwFilled = 0;
      double p_dosGap = -1;        // on the grid of the density of states, if stored; else < 0
      double p_zero = 0;           // the zero of both plots, as stored
      std::string p_axis;
      int p_wrapped = 0;      // the width the text was wrapped to
      wxStaticText *p_text;
      wxTextCtrl *p_from, *p_to;
};

#endif
