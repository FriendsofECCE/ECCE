// Global appearance of isosurfaces (MOs, densities, cubes) and of the unit
// cell, kept in the preferences file so it survives a restart (#881).
#ifndef SURFACESTYLE_H
#define SURFACESTYLE_H

#include <string>

namespace SurfaceStyle {

/// Free lobe colours; false when the four presets are in force.
bool customColors(double pos[3], double neg[3]);
/// The colours a surface is drawn with: custom ones, else the preset.
void colors(double pos[3], double neg[3]);
void setColors(const double pos[3], const double neg[3]);
/// Preset 0..3 = R/G, R/B, B/Y, L/D; clears custom colours.
void setPreset(int index);
int presetIndex();
void clearCustom();

/// Opacity in percent; unset means the old Semi-Transparent/Opaque choice.
bool opacityIsSet();
int opacityPercent(const std::string& legacyKey, bool legacyDefaultSemi);
void setOpacity(int percent);
void clearOpacity();
/// 1 - opacity, or `legacy` when no opacity was set.
double transparency(double legacy);

/// MO/cube surface drawing: 0 solid, 1 mesh, 2 contour, 3 cloud of dots.
const int SURFACE_TYPES = 4;
int surfaceType();
void setSurfaceType(int type);
/// The type's name on screen and in SurfDisplayTypeCmd.
const char *surfaceTypeName(int type);
/// Number of dots in a cloud.
int cloudDots();
void setCloudDots(int count);

void cellColor(double rgb[3]);
void setCellColor(const double rgb[3]);
bool cellLabels();
void setCellLabels(bool on);
/// Push the stored cell settings into SGLattice (at start-up).
void applyCell();

/// Coordination polyhedra (#1432): read, store and push to the viewer.
void polyhedra(bool& show, std::string& centres, std::string& cutoffs);
void setPolyhedra(bool show, const std::string& centres, const std::string& cutoffs);
/// Push the stored settings into CoordPolyhedra (at start-up).
void applyPolyhedra();

/// Forget every setting kept here.
void reset();

}  // namespace SurfaceStyle

#endif
