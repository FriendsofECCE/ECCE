// Turns on the wireframe's fog (#1005), fitted to the depth of all atoms in
// the present view.  The caller saves and restores GL_FOG_BIT | GL_ENABLE_BIT.
#ifndef WIREFRAMEFOG_H
#define WIREFRAMEFOG_H

#ifdef WIN32
#include <windows.h>
#endif
#include <GL/gl.h>

#include "inv/SbLinear.H"
#include "inv/elements/SoModelMatrixElement.H"
#include "inv/elements/SoViewingMatrixElement.H"
#include "inv/elements/SoViewVolumeElement.H"
#include "inv/ChemKit/ChemBaseData.H"
#include "inv/ChemKit/ChemDisplayParam.H"

#include "WireframeDepth.H"

inline void wireframeFog(SoState *state, const ChemBaseData *chemData,
	const ChemDisplayParam *cdp)
{
	//  Asked of the state, not of GL: a render cache then knows that it
	//  depends on the direction of view.
	SbMatrix m = SoModelMatrixElement::get(state);
	m.multRight(SoViewingMatrixElement::get(state));
	const int32_t n = chemData->getNumberOfAtoms();
	float nearest = 0, farthest = 0;
	for (int32_t i = 0; i < n; i++) {
		const SbVec3f p = chemData->getAtomCoordinates(i);
		const float d = -(p[0] * m[0][2] + p[1] * m[1][2] + p[2] * m[2][2] + m[3][2]);
		if (i == 0 || d < nearest) nearest = d;
		if (i == 0 || d > farthest) farthest = d;
	}
	const wireframedepth::Range r = wireframedepth::fade(nearest, farthest,
		SoViewVolumeElement::get(state).getNearDist(),
		cdp->displayStyle.getValue() != ChemDisplayParam::DISPLAY_WIREFRAME);
	if (!r.on) return;
	float bg[4];
	glGetFloatv(GL_COLOR_CLEAR_VALUE, bg);
	glFogi(GL_FOG_MODE, GL_LINEAR);
	glFogfv(GL_FOG_COLOR, bg);
	glFogf(GL_FOG_START, r.start);
	glFogf(GL_FOG_END, r.end);
	glEnable(GL_FOG);
}

#endif
