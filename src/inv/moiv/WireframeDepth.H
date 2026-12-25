// The wireframe's own depth cue and its small mark for waters (#1005).
// The numbers have no GL or Inventor in them, so that a plain test can
// check them (tests/jobstore/testWireframeDepth.C).
#ifndef WIREFRAMEDEPTH_H
#define WIREFRAMEDEPTH_H

#include <algorithm>

namespace wireframedepth {

// Linear fog from start to end, in distances from the eye.
struct Range { float start, end; bool on; };

// The fade is fitted to the atoms, not to the clip range, which is much
// deeper than the molecule and left the fade invisible.  A deep molecule's
// far side fades by 70 %; a shallow one less, so a small molecule turning
// edge-on does not flicker between pale and full.
inline Range fade(float nearest, float farthest, float clipNear, bool balls)
{
	const float FULL = 0.7f, DEEP = 12.0f;		// Angstrom
	Range r = {std::max(nearest, clipNear), 0.0f, false};
	const float depth = farthest - r.start;
	if (!(depth > 0.1f)) return r;
	//  Balls do not fade, so bonds between them fade less.
	const float strength = FULL * std::min(1.0f, depth / DEEP) * (balls ? 0.6f : 1.0f);
	r.end = r.start + depth / strength;
	r.on = true;
	return r;
}

// How much of the background a point at this distance has taken, 0 to 1.
inline float faded(const Range &r, float distance)
{
	if (!r.on) return 0.0f;
	return std::min(1.0f, std::max(0.0f, (distance - r.start) / (r.end - r.start)));
}

// An oxygen without any bond, beside a molecule that has bonds, is a water
// of a crystal structure (its hydrogens are not in the file).
inline bool isWaterMark(int atomicNumber, int bondsInScene)
{ return atomicNumber == 8 && bondsInScene > 0; }

// A 5 x 5 cross; the usual one is 10 x 9.
const int WATER_SIZE = 5;
inline const unsigned char *waterBitmap()
{
	static const unsigned char bits[WATER_SIZE] = {0x88, 0x50, 0x20, 0x50, 0x88};
	return bits;
}

// Halfway to the background.
inline void waterColor(const float *atom, const float *background, float *out)
{ for (int i = 0; i < 3; i++) out[i] = 0.5f * (atom[i] + background[i]); }

}

#endif
