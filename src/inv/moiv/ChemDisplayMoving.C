//  ChemDisplay while a trajectory plays (#570) or a hand turns the view (#420).
//
//  At rest every atom is a strip of its own, with facets far smaller than a
//  pixel; a software GL then spends its time setting up triangles.  Here all
//  spheres of a pass are one indexed triangle list, and so are all cylinders,
//  with facets for the size on screen.  What does not depend on the
//  coordinates (facets, colours, order) is kept from frame to frame.

#include <math.h>
#include <string.h>
#include <vector>
#ifdef WIN32
#include <windows.h>
#endif
#ifndef __gl_h_
#include <GL/gl.h>
#endif

#include "inv/elements/SoGLCacheContextElement.H"
#include "inv/ChemKit/ChemDisplay.H"
#include "inv/ChemKit/ChemBaseData.H"
#include "inv/ChemKit/ChemColor.H"
#include "inv/ChemKit/ChemDisplayParam.H"
#include "inv/ChemKit/ChemRadii.H"
#include "inv/ChemKit/ChemUnitSphere.H"
#include "inv/ChemKit/ChemUnitCylinder.H"

static bool s_moving = false;
static bool s_drawnMoving = false;

void ChemDisplay::setMoving(bool on) { s_moving = on; }
bool ChemDisplay::isMoving() { return s_moving; }

bool ChemDisplay::takeDrawnMoving()
{
	const bool was = s_drawnMoving;
	s_drawnMoving = false;
	return was;
}

ChemDisplay::Drawn& ChemDisplay::drawn()
{
	static Drawn d;
	return d;
}

//  Small systems are quick enough with all their facets.  A render cache
//  would keep this drawing after the trajectory has stopped.
bool ChemDisplay::movingNow(SoState *state) const
{
	if (!s_moving || globalNumberOfAtoms <= 1000) return false;
	SoGLCacheContextElement::shouldAutoCache(state,
		SoGLCacheContextElement::DONT_AUTO_CACHE);
	s_drawnMoving = true;
	return true;
}

namespace {

struct Vertex { float n[3], c[3], p[3]; };

//  Camera-facing half of the unit sphere: each vertex once, and triangles.
struct HalfSphere {
	int32_t depth;
	std::vector<SbVec3f> points;
	std::vector<GLuint> triangles;
	HalfSphere() : depth(0) { }
	void make(int32_t d)
	{
		if (d == depth) return;
		depth = d;
		points.clear();
		triangles.clear();
		const ChemUnitSphere unit(0.5f, d);
		const SbVec3f *strip = unit.getVertices();
		const int n = unit.getNumberOfVertices() / 2;
		std::vector<GLuint> id(n);
		for (int i = 0; i < n; i++) {
			size_t k = 0;
			while (k < points.size() && (points[k] - strip[i]).length() > 1e-5f) k++;
			if (k == points.size()) points.push_back(strip[i]);
			id[i] = k;
		}
		for (int i = 2; i < n; i++) {
			const GLuint a = id[i - 2], b = id[i - 1], c = id[i];
			if (a == b || b == c || a == c) continue;
			triangles.push_back(i % 2 ? b : a);
			triangles.push_back(i % 2 ? a : b);
			triangles.push_back(c);
		}
	}
};

//  A mesh of equal parts: the triangle list grows only.
struct Batch {
	std::vector<Vertex> v;
	std::vector<GLuint> index;
	size_t part, parts;       // vertices of a part, parts in `index`
	Batch() : part(0), parts(0) { }
	void draw(size_t n, size_t perPart, const std::vector<GLuint>& tri)
	{
		if (n == 0) return;
		if (part != perPart || index.size() != parts * tri.size()) {
			index.clear();
			parts = 0;
			part = perPart;
		}
		for (; parts < n; parts++)
			for (size_t t = 0; t < tri.size(); t++)
				index.push_back(parts * part + tri[t]);
		glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
		glDisableClientState(GL_TEXTURE_COORD_ARRAY);
		glInterleavedArrays(GL_C3F_V3F, 0, 0);   // sets the state, not the layout
		glEnableClientState(GL_NORMAL_ARRAY);
		glNormalPointer(GL_FLOAT, sizeof(Vertex), v[0].n);
		glColorPointer(3, GL_FLOAT, sizeof(Vertex), v[0].c);
		glVertexPointer(3, GL_FLOAT, sizeof(Vertex), v[0].p);
		glDrawElements(GL_TRIANGLES, n * tri.size(), GL_UNSIGNED_INT, &index[0]);
		glPopClientAttrib();
		ChemDisplay::drawn().batches++;
		ChemDisplay::drawn().triangles += n * tri.size() / 3;
	}
};

//  In a large system seen whole a ball is a few pixels wide and a bond one
//  or two: a round dot and a line look the same there, for one and two
//  vertices.  Nearer ones are larger, in steps of half a pixel.
const int32_t DOTS_FROM_ATOMS = 5000;
const float DOT_RADIUS = 4.0f, LINE_RADIUS = 2.0f;   // pixels, the nearest one

struct Flat {
	struct Point { float c[3], p[3]; };
	std::vector<Point> size[2 * 8 + 1];
	void clear() { for (auto& s : size) s.clear(); }
	void add(float width, const SbColor& colour, const SbVec3f& at)
	{
		int k = (int)(2.0f * width + 0.5f);
		k = k < 2 ? 2 : k > 16 ? 16 : k;
		Point pt;
		for (int q = 0; q < 3; q++) {
			pt.c[q] = 0.85f * colour[q];   // about the mean of a lit ball
			pt.p[q] = at[q];
		}
		size[k].push_back(pt);
	}
	void draw(GLenum mode)
	{
		glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_COLOR_BUFFER_BIT |
			GL_POINT_BIT | GL_LINE_BIT);
		glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
		glDisable(GL_LIGHTING);
		glDisable(GL_TEXTURE_2D);
		if (mode == GL_POINTS) {
			glEnable(GL_POINT_SMOOTH);
			glEnable(GL_ALPHA_TEST);     // round without blending
			glAlphaFunc(GL_GEQUAL, 0.5f);
		}
		for (int k = 2; k <= 16; k++) {
			if (size[k].empty()) continue;
			if (mode == GL_POINTS) glPointSize(0.5f * k);
			else glLineWidth(0.5f * k);
			glInterleavedArrays(GL_C3F_V3F, sizeof(Point), &size[k][0]);
			glDrawArrays(mode, 0, size[k].size());
			ChemDisplay::drawn().batches++;
			if (mode == GL_POINTS) ChemDisplay::drawn().dots += size[k].size();
			else ChemDisplay::drawn().lines += size[k].size() / 2;
		}
		glPopClientAttrib();
		glPopAttrib();
	}
};

float depthOf(const SbMatrix& m, const SbVec3f& c)
{
	const float w = c[0]*m[0][3] + c[1]*m[1][3] + c[2]*m[2][3] + m[3][3];
	return w > 1e-6f ? w : 1e-6f;
}

struct Ball { int32_t atom; float radius; };

const SbColor& atomColour(const ChemColor *cc, const ChemBaseData *cd, int32_t atom)
{
	switch (cc->atomColorBinding.getValue()) {
	  case ChemColor::ATOM_PER_ATOM:
		return cc->atomColor[atom];
	  case ChemColor::ATOM_PER_ATOM_INDEXED:
		return cc->atomColor[cd->getAtomIndex(atom)];
	  default:
		return cc->atomColor[0];
	}
}

void drawBalls(const std::vector<Ball>& balls, const ChemColor *cc,
	const ChemBaseData *cd, const SbRotation& facing, int32_t depth)
{
	static HalfSphere half;
	static Batch batch;
	half.make(depth);
	const size_t m = half.points.size();
	std::vector<SbVec3f> dir(m);
	for (size_t k = 0; k < m; k++) facing.multVec(half.points[k], dir[k]);
	batch.v.resize(balls.size() * m);
	Vertex *out = batch.v.empty() ? 0 : &batch.v[0];
	for (size_t i = 0; i < balls.size(); i++) {
		const SbVec3f at = cd->getAtomCoordinates(balls[i].atom);
		const float *col = atomColour(cc, cd, balls[i].atom).getValue();
		const float r = balls[i].radius;
		for (size_t k = 0; k < m; k++, out++) {
			const float *d = dir[k].getValue();
			for (int q = 0; q < 3; q++) {
				out->n[q] = d[q];
				out->c[q] = col[q];
				out->p[q] = at[q] + r * d[q];
			}
		}
	}
	batch.draw(balls.size(), m, half.triangles);
}

//  Facets for a circle of `pixels`: half a pixel from round is not seen in
//  a picture that changes at once.
int32_t depthFor(int32_t sides, int32_t most)
{
	int32_t d = (sides + 3) / 4;
	if (d < 3) d = 3;
	return d < most ? d : most;
}

}  // namespace

SbBool
ChemDisplay::movingSpheres(const ChemColor *cc, const ChemRadii *radii,
	const ChemBaseData *cd, SbBool doHydrogens, float radScale, const MFVec2i &index)
{
	std::vector<Ball> balls;
	const int binding = radii->atomRadiiBinding.getValue();
	for (int r = 0; r < index.getNum(); r++) {
		int32_t a, n;
		index[r].getValue(a, n);
		n = n == CHEM_DISPLAY_USE_REST_OF_ATOMS ? globalNumberOfAtoms : a + n;
		for (; a < n; a++) {
			if (!doHydrogens && cd->getAtomicNumber(a) == 1) continue;
			const int32_t k = binding == ChemRadii::RADII_PER_ATOM ? a :
				binding == ChemRadii::RADII_PER_ATOM_INDEXED ? cd->getAtomIndex(a) : 0;
			const Ball b = { a, radii->atomRadii[k] * radScale };
			balls.push_back(b);
		}
	}
	if (globalNumberOfAtoms > DOTS_FROM_ATOMS && atomPixelRadius < DOT_RADIUS) {
		static Flat dots;
		dots.clear();
		const float scale = pixelsPerUnitAtUnitDepth();
		SbVec3f front;
		currentRotation.multVec(SbVec3f(0, 0, 1), front);
		for (const Ball& b : balls) {
			const SbVec3f at = cd->getAtomCoordinates(b.atom);
			dots.add(2.0f * b.radius * scale / depthOf(currentMVP, at),
				atomColour(cc, cd, b.atom), at + front * b.radius);
		}
		dots.draw(GL_POINTS);
		return TRUE;
	}
	glColorMaterial(GL_FRONT, GL_DIFFUSE);
	glEnable(GL_COLOR_MATERIAL);
	drawBalls(balls, cc, cd, currentRotation,
		depthFor(polygonSidesFor(atomPixelRadius, 0.5f), unitSphere->getDepth()));
	glDisable(GL_COLOR_MATERIAL);
	return TRUE;
}

SbBool
ChemDisplay::movingCylinders(const ChemColor *cc, const ChemDisplayParam *cdp,
	const ChemBaseData *cd, const MFVec2i &index)
{
	const int style = cdp->bondCylinderDisplayStyle.getValue();
	if (cc->bondColorBinding.getValue() != ChemColor::BOND_PER_ATOM_HALF_BONDED ||
		style % 3 != ChemDisplayParam::BONDCYLINDER_SOCYLINDER_ROUNDCAP % 3 ||
		style >= ChemDisplayParam::BONDCYLINDER_LOD_NOCAP)
		return FALSE;

	static Batch batch;
	static std::vector<GLuint> tube;
	static int sides = 0;
	int s = polygonSidesFor(bondPixelRadius, 0.5f);
	if (s < 6) s = 6;
	if (s > unitCylinder->soSides) s = unitCylinder->soSides;
	if (s != sides) {
		sides = s;
		tube.clear();
		for (int i = 0; i < s; i++) {
			const GLuint a = 2 * i, b = 2 * ((i + 1) % s);
			const GLuint t[6] = { a, a + 1, b, b, a + 1, b + 1 };
			tube.insert(tube.end(), t, t + 6);
		}
	}
	std::vector<float> sn(s), cs(s);
	for (int i = 0; i < s; i++) {
		sn[i] = sin(i * 2.0 * M_PI / s);
		cs[i] = cos(i * 2.0 * M_PI / s);
	}

	const float rad = cdp->bondCylinderRadius.getValue();
	const SbBool doHydrogens = cdp->showHydrogens.getValue();
	const bool sticks = cdp->displayStyle.getValue() == ChemDisplayParam::DISPLAY_STICK;
	const bool asLines = globalNumberOfAtoms > DOTS_FROM_ATOMS &&
		bondPixelRadius < LINE_RADIUS;
	const float scale = asLines ? pixelsPerUnitAtUnitDepth() : 0.0f;
	static Flat lines;
	lines.clear();
	std::vector<char> ended(globalNumberOfAtoms, 0);
	std::vector<Ball> ends;
	size_t halves = 0;
	batch.v.clear();
	for (int r = 0; r < index.getNum(); r++) {
		int32_t bond, n;
		index[r].getValue(bond, n);
		n = n == CHEM_DISPLAY_USE_REST_OF_BONDS ? globalNumberOfBonds : bond + n;
		for (; bond < n; bond++) {
			if (renderedBonds[bond]) continue;    // the octree lists it twice
			renderedBonds[bond] = true;
			const int32_t atom[2] = { cd->getBondFrom(bond), cd->getBondTo(bond) };
			if (!doHydrogens && (cd->getAtomicNumber(atom[0]) == 1 ||
				cd->getAtomicNumber(atom[1]) == 1)) continue;
			const SbVec3f from = cd->getAtomCoordinates(atom[0]);
			const SbVec3f to = cd->getAtomCoordinates(atom[1]);
			if (asLines) {
				const SbVec3f mid = (from + to) * 0.5f;
				const float width = 2.0f * rad * scale / depthOf(currentMVP, mid);
				for (int h = 0; h < 2; h++) {
					const SbColor& col = atomColour(cc, cd, atom[h]);
					lines.add(width, col, h ? to : from);
					lines.add(width, col, mid);
				}
				continue;
			}
			SbVec3f axis = to - from;
			if (axis.normalize() <= 0.0f) continue;
			SbVec3f u = axis.cross(fabsf(axis[1]) < 0.9f ? SbVec3f(0, 1, 0) : SbVec3f(1, 0, 0));
			u.normalize();
			const SbVec3f w = axis.cross(u), mid = (from + to) * 0.5f;
			for (int h = 0; h < 2; h++, halves++) {
				const SbVec3f& lo = h ? mid : from;
				const SbVec3f& hi = h ? to : mid;
				const float *col = atomColour(cc, cd, atom[h]).getValue();
				const size_t base = batch.v.size();
				batch.v.resize(base + 2 * s);
				Vertex *out = &batch.v[base];
				for (int i = 0; i < s; i++, out += 2)
					for (int q = 0; q < 3; q++) {
						const float d = cs[i] * u[q] + sn[i] * w[q];
						out[0].n[q] = out[1].n[q] = d;
						out[0].c[q] = out[1].c[q] = col[q];
						// counter-clockwise from outside: high end first
						out[0].p[q] = hi[q] + rad * d;
						out[1].p[q] = lo[q] + rad * d;
					}
				if (!ended[atom[h]] && (sticks || bondCapAtAtom(atom[h]))) {
					ended[atom[h]] = 1;
					const Ball b = { atom[h], rad };
					ends.push_back(b);
				}
			}
		}
	}
	if (asLines) {
		lines.draw(GL_LINES);
		return TRUE;
	}
	glColorMaterial(GL_FRONT, GL_DIFFUSE);
	glEnable(GL_COLOR_MATERIAL);
	batch.draw(halves, 2 * s, tube);
	//  One ball at each open end stands in for the caps of all its bonds.
	drawBalls(ends, cc, cd, currentRotation, depthFor(s, 16));
	glDisable(GL_COLOR_MATERIAL);
	return TRUE;
}
