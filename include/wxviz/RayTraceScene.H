/**
 * @file
 *
 * What a viewer shows, as a scene for ECCE's own ray tracer.
 */
#ifndef RAYTRACESCENE_H_
#define RAYTRACESCENE_H_

#include <string>

#include "util/RayTracer.H"

class SGViewer;

class RayTraceScene
{
  public:
    // The viewer's camera for a width x height picture; atoms and bonds as
    // spheres and cylinders, read from the ChemDisplay nodes as they draw
    // them; every other shape as its triangles and lines.  Line widths are
    // measured against the canvas, refHeight pixels high.  notes: what was
    // left out, for the log (empty when nothing).
    static void collect(SGViewer *viewer, int width, int height, int refHeight,
                        raytrace::Scene &scene, std::string *notes = 0);
    // A ray-traced PNG of the view, opt.width x opt.height.
    static bool image(SGViewer *viewer, const std::string &pngPath,
                      const raytrace::Options &opt, std::string &msg,
                      raytrace::Stats *stats = 0);
};

#endif
