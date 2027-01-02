// File > Ray-traced Image (PNG)...: size, quality and look of a picture drawn
// by ECCE's own ray tracer.
#ifndef RAYTRACEOPTIONSDIALOG_H
#define RAYTRACEOPTIONSDIALOG_H

#include <wx/dialog.h>

#include "util/RayTracer.H"

class wxCheckBox;
class wxChoice;
class wxSpinCtrl;

class RayTraceOptionsDialog : public wxDialog
{
  public:
    // The fields start from opt; white: the background box.
    RayTraceOptionsDialog(wxWindow *parent, const raytrace::Options &opt, bool white);

    // The choices made; the background colour is left to the caller.
    raytrace::Options options() const;
    bool white() const;

  private:
    raytrace::Options p_start;
    wxSpinCtrl *p_width, *p_height;
    wxChoice *p_look, *p_quality;
    wxCheckBox *p_shadows, *p_ao, *p_outlines, *p_fog, *p_fit, *p_white, *p_gradient;

    // The look sets the boxes and the quality below it.
    void showOptions(const raytrace::Options &opt);
};

#endif
