#ifndef BANDPANEL__H
#define BANDPANEL__H

#include <wx/choice.h>
#include <utility>
#include <memory>
#include <string>
#include <vector>
#include <wx/frame.h>
#include <wx/weakref.h>
#include "PropertyPanel.H"
#include "util/BandPlot.H"

class wxStaticText;
class wxTextCtrl;
class OptionsFold;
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

      //  Text of three lines, one row of buttons and a plot of 250 pixels.
      virtual int minimumHeight() const { return 350; }
      virtual int openingHeight() const { return 440; }

      int points() const { return p_band ? p_band->points() : 0; }
      int bands() const { return p_band ? p_band->bands() : 0; }
      /** Height of the plot in the panel, in pixels. */
      int plotHeight() const;
      /** Both spins are stored. */
      bool spinPolarized() const { return !p_dwBands.empty() || !p_dosDw.empty(); }
      /** Energies of the density of states, 0 without one. */
      int dosPoints() const { return (int)p_dosE.size(); }
      /** Elements or site labels with a curve of their own in the density of states. */
      int dosParts() const { return (int)p_parts.size(); }
      /** Shows the split with this name in the list; false: there is none. */
      bool chooseSplit(const wxString& name);
      /** The names in the list, separated by "|"; empty without a list. */
      wxString splits() const;
      /** The sentence above the plot. */
      wxString text() const;
      /** Energy window in eV relative to the plot's zero; hi <= lo: everything. */
      void setWindow(double lo, double hi);
      /** Bands and density of states in a window of their own that follows
          the energy window of the panel; raises it when it is open. */
      bool openWindow();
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
      /** The two plots side by side, on the panel or in the window. */
      wxSizer *makePlots(wxWindow *parent, XYPlotCanvas **bands, XYPlotCanvas **dos);
      void drawBands(XYPlotCanvas *canvas, XYPlotCanvas *dosCanvas);
      void drawDos(XYPlotCanvas *canvas, double lo, double hi);
      /** Stored energy up to which states are filled; infinite: not known. */
      double fillLevel() const;
      /** A curve in the colours for filled and empty, cut at the level. */
      void addSplit(XYPlotCanvas *canvas, const std::vector<double>& x, const std::vector<double>& y,
                    double level, bool spinDown);
      void addKey(XYPlotCanvas *canvas);
      void loadParts();
      /** The curves of the chosen split; fills p_parts. */
      void splitParts();
      void showSplit();
      wxString partWords() const;
      std::unique_ptr<BandPlot> p_band;
      XYPlotCanvas *p_canvas, *p_dosCanvas;
      XYPlotCanvas *p_winCanvas = nullptr, *p_winDos = nullptr;   // owned by p_winFrame
      wxWeakRef<wxFrame> p_winFrame;
      OptionsFold *p_options = nullptr;
      double p_lo = 0, p_hi = 0;   // the energy window; p_hi <= p_lo: everything
      //  Density of states as stored: energy, states per eV, states below.
      std::vector<double> p_dosE, p_dosD, p_dosN;
      //  Spin polarised runs: spin down beside the spin up of BANDS and the DOS parts
      //  of both spins; empty without spin.  p_dwBands is points x bands, as BANDS.
      std::vector<double> p_dwBands, p_dosUp, p_dosDw;
      int p_dwFilled = 0;
      std::unique_ptr<BandPlot> p_down;   // spin down, for its words and .csv
      //  Shares of the elements or site labels in the density of states, on its energies.
      struct Part { std::string label; wxColour colour; std::vector<double> total, up, down; };
      std::vector<Part> p_parts;
      std::vector<Part> p_columns;        // as stored: one per element, site and shell
      wxChoice *p_split = nullptr;        // elements, shells, then both for each element
      std::vector<std::pair<int, std::string>> p_splits;    // periodicparts::Split and element
      double p_dosGap = -1;        // on the grid of the density of states, if stored; else < 0
      double p_dosLevel = NAN;     // filled up to here, for a density of states without bands
      double p_zero = 0;           // the zero of both plots, as stored
      std::string p_axis;
      int p_wrapped = 0;      // the width the text was wrapped to
      wxStaticText *p_text;
      wxTextCtrl *p_from, *p_to;
};

#endif
