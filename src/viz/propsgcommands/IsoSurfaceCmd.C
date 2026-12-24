#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>
#include <iostream>
using std::vector;

// Surface diagnostics, only with ECCE_DEBUG_ISO set.
static bool isoDebug() { static const bool on = getenv("ECCE_DEBUG_ISO") != 0; return on; }
#define ISO_LOG if (!isoDebug()) {} else std::cerr
static bool espDebug() { static const bool on = getenv("ECCE_ESP_DEBUG") != 0; return on; }
#define ESP_LOG if (!espDebug()) {} else std::cerr
  using std::cout;
  using std::endl;
#include "inv/nodes/SoSwitch.H"
#include "inv/misc/SoChildList.H"
#include "inv/nodes/SoShapeHints.H"
#include "inv/nodes/SoIndexedTriangleStripSet.H"

#include "util/ErrMsg.H"

#include "tdat/Fukui.H"
#include "tdat/SingleGrid.H"

#include "inv/ChemKit/SFVec3i.H"
#include "inv/ChemKit/ChemLattice3.H"
#include "inv/ChemKit/ChemIso.H"
#include "inv/ChemKit/ChemContour.H"

#include "viz/SGContainer.H"
#include "viz/DotCloudNode.H"
#include "viz/IsoSurfaceCmd.H"
#include "viz/ComputeMoCmd.H"

IsoSurfaceCmd::IsoSurfaceCmd(const string& name, Receiver *receiver,
                             IPropCalculation *calc)
  : PropCmd(name, receiver, calc)
{
  init();
}

IsoSurfaceCmd::~IsoSurfaceCmd() 
{ 
}

void IsoSurfaceCmd::init()
{
   addParameter(new CommandParameter("transparency", 0.5));

   addParameter(new CommandParameter("positiveRed", 0.5));
   addParameter(new CommandParameter("positiveGreen", 0.5));
   addParameter(new CommandParameter("positiveBlue", 0.5));
   addParameter(new CommandParameter("negativeRed", 0.5));
   addParameter(new CommandParameter("negativeBlue", 0.5));
   addParameter(new CommandParameter("negativeGreen", 0.5));

   //  The colour range for a potential-mapped surface.  Auto by
   //  default, which measures it from the shell being drawn; a caller
   //  that sets colorAuto false supplies its own, which is what the
   //  panel's manual range does.
   addParameter(new CommandParameter("colorAuto", true));
   addParameter(new CommandParameter("colorMin", -0.05));
   addParameter(new CommandParameter("colorMax", 0.05));

   //  The cutoff to build the surface at; 0 or less means the field
   //  type's default below.  A caller that knows the user's cutoff passes
   //  it: building at the default first showed that surface for a frame
   //  or two before IsoValueCmd replaced it (#226).
   addParameter(new CommandParameter("isovalue", 0.0));
   //  NCI only: s is ignored where the density is above this (au).
   addParameter(new CommandParameter("rhoCutoff", NCI_RHO_CUTOFF));

}

bool IsoSurfaceCmd::execute()
{
  SGContainer *sg = dynamic_cast<SGContainer*>(getReceiver());

   // Get computed grid info.  
   SingleGrid *gridStruct = sg->getCurrentGrid();
   if (gridStruct != 0) {

      string fieldType = gridStruct->type();
      ISO_LOG << "ISO: field '" << fieldType << "', grid "
                << gridStruct->dimensions()[0] << "x"
                << gridStruct->dimensions()[1] << "x"
                << gridStruct->dimensions()[2]
                << ", colour field "
                << (gridStruct->colorFieldData() ? "present" : "absent")
                << std::endl;

      //  An electron density is non-negative, so it has no second lobe.
      //  An ESP-mapped surface IS a density surface -- the potential only
      //  decides its colour -- so it behaves the same way.  Asked once
      //  here because the question is asked in three places below, and
      //  three copies of a string comparison is how one of them gets
      //  missed.
      const bool nci = (fieldType == NCI_FIELD_TYPE);
      bool densityLike = (fieldType == "Density" || nci ||
                          fieldType == ELF_FIELD_TYPE ||
                          fieldType == LOL_FIELD_TYPE ||
                          fieldType == ESP_FIELD_TYPE ||
                          fieldType == ESP_CHARGES_FIELD_TYPE);
      Fukui::Kind kind;
      const bool fukui = Fukui::kindOf(fieldType, kind);
      //  One squared orbital has no negative lobe either.
      if (fukui && (kind == Fukui::PLUS_LUMO || kind == Fukui::MINUS_HOMO))
        densityLike = true;
      unsigned int resX = gridStruct->dimensions()[0];
      unsigned int resY = gridStruct->dimensions()[1];
      unsigned int resZ = gridStruct->dimensions()[2];
      double xStart = gridStruct->origin()[0];
      double yStart = gridStruct->origin()[1];
      double zStart = gridStruct->origin()[2];
      double xEnd = gridStruct->corner()[0];
      double yEnd = gridStruct->corner()[1];
      double zEnd = gridStruct->corner()[2];
      float *field = gridStruct->fieldData();

      float xDelta = (xEnd-xStart)/(resX-1);
      float yDelta = (yEnd-yStart)/(resY-1);
      float zDelta = (zEnd-zStart)/(resZ-1);

      unsigned int gridRes = resX * resY * resZ;

      // Get bounding box for (uniform) ChemLattice3
      // X range
      float bBox[6];
      bBox[0] = xStart;
      bBox[1] = xEnd;
      // Y range
      bBox[2] = yStart;
      bBox[3] = yEnd;
      // Z range
      bBox[4] = zStart;
      bBox[5] = zEnd;

      int32_t dims[3];
      dims[0] = resX;
      dims[1] = resY;
      dims[2] = resZ;


      sg->clearGridScene();
      SoSwitch *moRoot = sg->getMORoot();

      // Too bad you have to know the internal structure...
      SoSwitch *isoSwitch = (SoSwitch*)(sg->getMORoot()->getChild(0));

      // Create some default colors for isosurfaces
      double transparency = getParameter("transparency")->getDouble();

      double posR = getParameter("positiveRed")->getDouble();
      double posG = getParameter("positiveGreen")->getDouble();
      double posB = getParameter("positiveBlue")->getDouble();
      double negR = getParameter("negativeRed")->getDouble();
      double negG = getParameter("negativeGreen")->getDouble();
      double negB = getParameter("negativeBlue")->getDouble();

      uint32_t posColor = SbColor(posR, posG, posB).getPackedValue(transparency);
      uint32_t negColor = SbColor(negR, negG, negB).getPackedValue(transparency);
      uint32_t zeroColor = SbColor(1.0, 0.7, 0.0).getPackedValue(transparency);
      uint32_t positiveLobeColor,negativeLobeColor;

      // How does MI handle freeing its memory (e.g, lattice)?
      ChemLattice3 *lattice;

      if ((resX == resY) && (resX == resZ)) {
         // Lattice is UNIFORM
         lattice = new ChemLattice3(LATTICE_DATA_FLOAT32, LATTICE_COORD_UNIFORM);
         lattice->coord.setValues(0, 6, bBox);
      }

      else {
         // Lattice is RECTILINEAR
         lattice = new ChemLattice3(LATTICE_DATA_FLOAT32, LATTICE_COORD_RECTILINEAR);
         // Specify x,y, and z coordinates
         float *coords = new float[resX+resY+resZ];

         unsigned int kdx = 0;
         int idx;
         for (idx=0; idx<resX; idx++) {
            coords[kdx] = xStart + idx*xDelta;
            kdx++;
         }
         for (idx=0; idx<resY; idx++) {
            coords[kdx] = yStart + idx*yDelta;
            kdx++;
         }
         for (idx=0; idx<resZ; idx++) {
            coords[kdx] = zStart + idx*zDelta;
            kdx++;
         }
         lattice->coord.setValues(0, resX+resY+resZ, coords);

         delete[] coords;
      }


      // Set the lattice dimensions
      lattice->dimension.setValue(dims);

      //  A second data variable holds the field the surface is COLOURED
      //  by, where one was computed -- the electrostatic potential on an
      //  electron density surface.  The lattice interleaves its
      //  variables, stride nDataVar, as ContourLib and IsoLib both read
      //  it; this is what the original "if a color field is used, make
      //  this =2" comment was waiting for.
      float *colorField = gridStruct->colorFieldData();
      const int nDataVar = (colorField != 0) ? 2 : 1;

      if (colorField != 0) {
        ESP_LOG << "ESP: building a colour-mapped surface, "
                  << resX << "x" << resY << "x" << resZ
                  << ", range " << gridStruct->colorFieldMin()
                  << " to " << gridStruct->colorFieldMax() << std::endl;
      }

      lattice->nDataVar = nDataVar;

      // Copy the appropriate field into the (Molecular Inventor) lattice data

      ((SoMFFloat *)(lattice->data))->setNum(gridRes*nDataVar);
      float *latticeData = ((SoMFFloat *)(lattice->data))->startEditing();
      EE_RT_ASSERT(latticeData,EE_FATAL,"Unexpected Null pointer.");

      //  |sign(lambda2)rho| is rho itself, so the cut-off needs no second
      //  field and can be moved without recomputing the grid.
      const float rhoCut = (float)getParameter("rhoCutoff")->getDouble();
      if (colorField != 0) {
         for (int idx=0; idx<gridRes; idx++) {
            const bool dense = nci && fabsf(colorField[idx]) >= rhoCut;
            latticeData[idx*2]     = dense ? 100.0f : field[idx];
            latticeData[idx*2 + 1] = colorField[idx];
         }
      } else {
         for (int idx=0; idx<gridRes; idx++) {
            latticeData[idx] = field[idx];
         }
      }
      ((SoMFFloat *)(lattice->data))->finishEditing();

      //  0.002 for a potential map, the molecular surface, rather than
      //  the 0.05 a density blob is drawn at.  See MoPanel's note: at
      //  0.05 the potential is negative almost everywhere and the map
      //  is uniformly red whatever the colour scale.
      float isovalue = (fieldType == ESP_FIELD_TYPE ||
                        fieldType == ESP_CHARGES_FIELD_TYPE) ? 0.002f
                                                             : 0.05f;
      if (fieldType == ELF_FIELD_TYPE) isovalue = 0.8f;
      if (fieldType == LOL_FIELD_TYPE || nci) isovalue = 0.5f;
      if (fieldType == DEFORMATION_FIELD_TYPE) isovalue = (float)DEFORMATION_ISOVALUE;
      if (fukui) isovalue = (float)Fukui::ISOVALUE;

      //  Scale the colour ramp to the potential ON THIS SURFACE.
      //
      //  Done here rather than where the potential was computed,
      //  because this is where the isovalue is known.  A map is read on
      //  one particular shell, and only the values that shell carries
      //  should set the scale: computing it from a density band guessed
      //  in advance gave +/- 2.4 Hartree/e where the surface itself
      //  carries hundredths, and the whole surface came out one colour.
      const bool colorAuto = getParameter("colorAuto")->getBoolean();

      if (nci) {
        //  The scale is the field's definition, not something to fit.
        gridStruct->colorFieldMin(NCI_COLOR_MIN);
        gridStruct->colorFieldMax(NCI_COLOR_MAX);
      }

      if (colorField != 0 && !colorAuto && !nci) {
        //  An explicit range from the panel wins over any measurement.
        const double lo = getParameter("colorMin")->getDouble();
        const double hi = getParameter("colorMax")->getDouble();
        if (hi > lo) {
          gridStruct->colorFieldMin((float)lo);
          gridStruct->colorFieldMax((float)hi);
          ISO_LOG << "ISO: colour range set manually to " << lo
                    << " .. " << hi << std::endl;
        }
      }

      if (colorField != 0 && colorAuto && !nci) {
        vector<float> shell;
        const float lo = 0.5f*isovalue;
        const float hi = 2.0f*isovalue;
        for (unsigned int idx = 0; idx < gridRes; idx++) {
          const float d = field[idx];
          if (d < lo || d > hi) continue;
          const float v = colorField[idx];
          if (v != v || v > 1.0e30f || v < -1.0e30f) continue;
          shell.push_back(v < 0.0f ? -v : v);
        }
        if (shell.size() >= 32) {
          const size_t at = (size_t)(0.95*(shell.size() - 1));
          std::nth_element(shell.begin(), shell.begin() + at, shell.end());
          const float extreme = shell[at];
          if (extreme > 0.0f) {
            gridStruct->colorFieldMin(-extreme);
            gridStruct->colorFieldMax(extreme);
            ISO_LOG << "ISO: colour scaled to the isovalue " << isovalue
                      << " shell (" << shell.size() << " points), range +/- "
                      << extreme << std::endl;
          }
        } else {
          ISO_LOG << "ISO: only " << shell.size()
                    << " points near the isovalue; keeping the range"
                    << std::endl;
        }
        //  An explicit request still wins over anything measured.
        const char *override = getenv("ECCE_ESP_RANGE");
        if (override != 0 && *override != '\0') {
          const double range = atof(override);
          if (range > 0.0) {
            gridStruct->colorFieldMin(-range);
            gridStruct->colorFieldMax(range);
            ISO_LOG << "ISO: colour range set to +/- " << range
                      << " by ECCE_ESP_RANGE" << std::endl;
          }
        }
      }

      const double requested = getParameter("isovalue")->getDouble();
      const float threshold = requested > 0.0 ? (float)requested : isovalue;
      ISO_LOG << "ISO: building at threshold " << threshold << std::endl;

      // Since we only deal with absolute values of isovalues:
      if (threshold > 0.0) {
         positiveLobeColor = posColor;
         negativeLobeColor = negColor;
      }
      else {    // = 0.0
         positiveLobeColor = zeroColor;
         negativeLobeColor = zeroColor;
      }

      //-------------------------------------------------------------
      // chemIso = shapeHints + isosurf1 [+ isosurf2]

      SoSeparator *chemIso = new SoSeparator;

      SoShapeHints *shapeHints = new SoShapeHints;
      shapeHints->vertexOrdering = SoShapeHints::COUNTERCLOCKWISE;
      shapeHints->faceType = SoShapeHints::CONVEX;
      // SOLID causes one-sided lighting on the isosurface.
      // Let's make it two-sided for now (no SOLID shapeType) and
      // eventually allow the user to toggle this via a VOD Details dialog.
      shapeHints->shapeType = SoShapeHints::SOLID;

      chemIso->addChild(shapeHints);

      ChemIso *isosurf1 = new ChemIso;
      isosurf1->regenerate(true);

      isosurf1->data = lattice;
      isosurf1->color = NULL;

      isosurf1->dataVar = 0;
      isosurf1->colorVar = 0;

      if (colorField != 0) {
         //  IsoLib fills per-vertex colours by looking the colour
         //  variable up in this ramp, stretched over minValue..maxValue.
         isosurf1->color = lattice;
         isosurf1->colorVar = 1;
         ESP_LOG << "ESP: colour lattice attached" << std::endl;
         setPotentialRamp(isosurf1, gridStruct->colorFieldMin(),
                          gridStruct->colorFieldMax(), transparency, nci);
         //  Low s is inside an NCI region, the reverse of a density blob.
         if (nci) isosurf1->flipNormals = true;
      }

      isosurf1->threshold.setValue(threshold);

#ifndef MI10
      /* Well, I guess I sort of screwed you over here, but nothing that can't be
         corrected easily.  What I did was, instead of deriving ChemIso from
         SoIndexedTriangleStripSet, ChemIso now has an instance of
         SoIndexedTriangleStripSet as a child.  Therefore, you need to do the
         following to your code: */

      SoChildList *childList = isosurf1->getChildren();
      SoIndexedTriangleStripSet *triStrip = (SoIndexedTriangleStripSet *)(*childList)[0];
      SoVertexProperty *vp =
         (SoVertexProperty *)triStrip->vertexProperty.getValue();
      //  Not for a colour-mapped surface: IsoLib fills this array with
      //  one colour per vertex when it generates, and a single packed
      //  value here is what it would have to overwrite.  See the note
      //  in IsoValueCmd, which had the same line.
      if (colorField == 0) vp->orderedRGBA.setValue(positiveLobeColor);

      /* The same sort of thing would apply to ChemContour and ChemContour2 but
         instead of SoIndexedTriangleStripSet, it would be an instance of an
         SoIndexedLineSet. */
#else
      SoVertexProperty *vp =
         (SoVertexProperty *)isosurf1->vertexProperty.getValue();
      vp->orderedRGBA.setValue(positiveLobeColor);
#endif


      ISO_LOG << "ISO: isosurface built" << std::endl;
      chemIso->addChild(isosurf1);


      // For other than Density field, we want to display both positive and
      // negative lobes (isosurfaces).
      if (!densityLike) {
         ChemIso *isosurf2 = new ChemIso;
         isosurf2->regenerate(true);

         isosurf2->data = lattice;
         isosurf2->color = NULL;

         //    isosurf2->minValue.setValue(fieldMin);
         //    isosurf2->maxValue.setValue(fieldMax);

         isosurf2->dataVar = 0;
         isosurf2->colorVar = 0;
         isosurf2->threshold.setValue(-threshold);

#ifndef MI10
         childList = isosurf2->getChildren();
         triStrip = (SoIndexedTriangleStripSet *)(*childList)[0];
         vp = (SoVertexProperty *)triStrip->vertexProperty.getValue();
         vp->orderedRGBA.setValue(negativeLobeColor);
#else
         vp = (SoVertexProperty *)isosurf2->vertexProperty.getValue();
         vp->orderedRGBA.setValue(negativeLobeColor);
#endif

         isosurf2->generateNormals = true;
         isosurf2->flipNormals = true;

         chemIso->addChild(isosurf2);

         // This seems to be equivalent to having a 'regenerate' on each isosurf
         //    chemIso->enableNotify(true);
      }
      //-------------------------------------------------------------
      // "Mesh"

      ChemContour *chemMesh = new ChemContour;

      chemMesh->lattice = lattice;

      chemMesh->iAxis.setValue(true);
      chemMesh->jAxis.setValue(true);
      chemMesh->kAxis.setValue(true);
      chemMesh->dataVar = 0;

      chemMesh->levels.set1Value(0, threshold);
      chemMesh->orderedRGBA.set1Value(0, positiveLobeColor);

      // For other than Density field, we want to display both positive and
      // negative lobes (isosurfaces)
      if (!densityLike) {
         chemMesh->levels.set1Value(1, -threshold);
         chemMesh->orderedRGBA.set1Value(1, negativeLobeColor);
      }

      // Putting the 'regenerate' here (at the end) seems to be very crucial
      // for this node to get re-displayed.
      ISO_LOG << "ISO: mesh built" << std::endl;
      chemMesh->regenerate(true);

      //-------------------------------------------------------------
      //-------------------------------------------------------------
      // "Contours"

      ChemContour *chemContour = new ChemContour;

      chemContour->lattice = lattice;

      chemContour->iAxis.setValue(true);
      chemContour->jAxis.setValue(false);
      chemContour->kAxis.setValue(false);
      chemContour->dataVar = 0;

      chemContour->levels.set1Value(0, threshold);
      chemContour->orderedRGBA.set1Value(0, positiveLobeColor);
      //  vp = (SoVertexProperty *)chemContour->vertexProperty.getValue();
      //  vp->orderedRGBA.setValue(positiveLobeColor);

      // For other than Density field, we want to display both positive and
      // negative lobes (isosurfaces)
      if (!densityLike) {
         chemContour->levels.set1Value(1, -threshold);
         chemContour->orderedRGBA.set1Value(1, negativeLobeColor);
      }

      // Putting the 'regenerate' here (at the end) seems to be very crucial
      // for this node to get re-displayed.
      ISO_LOG << "ISO: contour built" << std::endl;
      chemContour->regenerate(true);


      //-------------------------------------------------------------

      // Note that the order here much match the order in SurfDisplayType.
      isoSwitch->addChild(chemIso);
      isoSwitch->addChild(chemMesh);
      isoSwitch->addChild(chemContour);
      if (DotCloudNode::canDraw(gridStruct)) {
         const double pos[3] = {posR, posG, posB}, neg[3] = {negR, negG, negB};
         isoSwitch->addChild(DotCloudNode::create(pos, neg));
      }

      isoSwitch->whichChild = 0;    // Set according to Surface display type

      moRoot->whichChild = 0;
   }
   return true;

}


/////////////////////////////////////////////////////////////////////////////
// Description
//   The colour ramp for a potential-mapped surface.
//
//   Red where the potential is negative and blue where it is positive,
//   which is the convention every text and every other viewer uses; the
//   range is symmetric about zero so that white is the neutral potential
//   rather than the middle of whatever range this molecule happens to
//   span.
/////////////////////////////////////////////////////////////////////////////
void IsoSurfaceCmd::potentialRampColor(double t, double& r, double& g,
                                       double& b)
{
   if (t < 0.0) {                 // red -> white
      r = 1.0;  g = 1.0 + t;  b = 1.0 + t;
   } else {                       // white -> blue
      r = 1.0 - t;  g = 1.0 - t;  b = 1.0;
   }
}


//  A molecule with no charges at all would give a zero-width range, which
//  would put every vertex at one end of the ramp.
void IsoSurfaceCmd::potentialRampRange(float& minValue, float& maxValue)
{
   if (maxValue <= minValue) {
      minValue = -1.0;
      maxValue =  1.0;
   }
}


void IsoSurfaceCmd::nciRampColor(double t, double& r, double& g, double& b)
{
   //  Green sits at sign(lambda2)rho = 0 on the fixed scale.
   const double zero = -1.0 + 2.0*(-NCI_COLOR_MIN)/(NCI_COLOR_MAX - NCI_COLOR_MIN);
   if (t < zero) {                // blue -> green
      const double f = (t + 1.0)/(zero + 1.0);
      r = 0.0;  g = f;  b = 1.0 - f;
   } else {                       // green -> red
      const double f = (t - zero)/(1.0 - zero);
      r = f;  g = 1.0 - f;  b = 0.0;
   }
}


void IsoSurfaceCmd::setPotentialRamp(ChemIso *isosurf, float minValue,
                                     float maxValue, double transparency,
                                     bool nci)
{
   const int steps = 64;

   isosurf->orderedRGBA.setNum(steps);
   uint32_t *ramp = isosurf->orderedRGBA.startEditing();

   for (int i = 0; i < steps; i++) {
      //  -1 at the negative extreme, +1 at the positive.
      const double t = 2.0*i/(steps-1) - 1.0;

      double r, g, b;
      if (nci) nciRampColor(t, r, g, b);
      else potentialRampColor(t, r, g, b);
      ramp[i] = SbColor(r, g, b).getPackedValue(transparency);
   }
   isosurf->orderedRGBA.finishEditing();

   potentialRampRange(minValue, maxValue);
   isosurf->minValue.setValue(minValue);
   isosurf->maxValue.setValue(maxValue);
}
