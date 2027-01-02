/**
 * @file MolSurfaceView.H
 *
 * Controls and drawing of the molecular and solvent-accessible surface (#969).
 * They need coordinates and radii only.  The MOs/Surfaces panel holds one; a
 * calculation without orbitals gets a Surfaces panel of its own.
 */
#ifndef MOLSURFACEVIEW_HH
#define MOLSURFACEVIEW_HH

#include <memory>
#include <string>
#include <vector>
#include <wx/panel.h>
#include <wx/timer.h>
#include "dock/MolSurface.H"
#include "VizPropertyPanel.H"

class Builder;
class SbColor;
class SGContainer;
class SoSeparator;
class wxButton;
class wxCheckBox;
class wxChoice;
class wxColourPickerCtrl;
class wxSpinCtrl;
class wxSpinCtrlDouble;
class wxStaticText;

/** One surface with a colour per vertex; atoms stay selectable through it. */
SoSeparator *surfaceMeshNode(const MolSurface::Mesh& mesh,
                             const std::vector<SbColor>& colours, float transparency);
/** Van der Waals radius, or an estimate where the table has none. */
double surfaceRadius(int atomicNumber);

class MolSurfaceView : public wxPanel
{
  public:
    static const char *MOLECULAR, *ACCESSIBLE;   // the names in the Surfaces list
    static bool isKind(const std::string& name);

    explicit MolSurfaceView(PropertyPanel *host);
    ~MolSurfaceView();

    void show(const std::string& kind);
    void hide();
    /** Remove a surface whose panel is gone from the Builder's scene. */
    static void dropOrphan(Builder *builder);

    //  Scripting: the view that belongs to a calculation (or null), and its controls.
    static MolSurfaceView *of(IPropCalculation *calculation);
    bool setProbe(double angstrom);
    /** "one", "element" or "charge" (n-th charge set, from 1). */
    bool setColour(const std::string& how, int n = 1);
    /** Which atoms: "all", "selected", "unselected" or "protein" (#1555). */
    bool setPart(const std::string& part);
    /** Takes the viewer's selection as the part's atoms ("Use selection"). */
    void useSelection();
    /** The surface's clearness in percent, 0 (opaque) to 95, as the panel's box. */
    bool setClear(int percent);
    bool busy() const { return p_job != nullptr; }
    bool measured() const { return p_mesh != nullptr; }   // done, or failed
    /** One line: shown, kind, probe, colour, area, volume, atoms, of, busy. */
    std::string info() const;

  private:
    struct Job;
    SGContainer *scene() const;
    void onTimer(wxTimerEvent&);
    void start();
    void draw();
    void report(const wxString& text);
    std::string atomState() const;
    bool cellOf(MolSurface::Cell& cell) const;   // false: no lattice
    void partChosen();

    PropertyPanel *p_host;
    wxCheckBox *p_show;
    wxChoice *p_part;
    wxButton *p_useSelection;
    wxChoice *p_colour;
    wxColourPickerCtrl *p_picker;
    wxSpinCtrlDouble *p_probe;
    wxSpinCtrl *p_clear;
    wxStaticText *p_text;
    std::vector<std::string> p_chargeKeys;   // choices 2, 3, ...
    //  The selection as it was when taken: a frame change or a click on an
    //  atom afterwards must not change which part has the surface.
    std::vector<int> p_frozen;
    std::string p_kind, p_state;             // what the shown or running mesh is for
    std::shared_ptr<Job> p_job, p_mesh;      // running; finished
    wxTimer p_timer;
};

class SurfacesPanel : public VizPropertyPanel
{
  DECLARE_DYNAMIC_CLASS(SurfacesPanel)

  public:
    SurfacesPanel() : p_view(0), p_kind(0) {}
    virtual bool Create(IPropCalculation *calculation, wxWindow *parent,
            wxWindowID id=wxID_ANY, const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize, long style=wxTAB_TRAVERSAL,
            const wxString& name="Surfaces");
    //  The surface goes with every other panel's picture, so it never
    //  takes the viewer from one.
    virtual bool drawsInViewer() const { return false; }
    virtual void openedByUser() { select(""); }
    virtual void closedByUser() { p_view->hide(); }
    void select(const std::string& kind);   // "" = the one in the list
    MolSurfaceView *view() const { return p_view; }

  private:
    MolSurfaceView *p_view;
    wxChoice *p_kind;
};

#endif
