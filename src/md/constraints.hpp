// Fixed distances inside molecules (rigid water, rigid bonds): the equations of
// each molecule are solved together by Newton's method (M-SHAKE: Kraeutler, van
// Gunsteren, Huenenberger, J. Comput. Chem. 22, 501 (2001)), the velocities
// exactly by one linear system (RATTLE).
#pragma once
#include <vector>
#include "system.hpp"

namespace md {

enum class Weights { Masses, Unit };   // Unit for minimisation, which has no masses

// Moves the atoms along the constrained directions of x0, the positions before
// a step h (with the same images), until every length is right to 1e-13; v,
// if given, changes with them.
void constrain_positions(System& s, const std::vector<Vec3>& x0, Weights w = Weights::Masses,
                         std::vector<Vec3>* v = nullptr, double h = 0);
// Takes the parts out of v that would change a constrained length.
void constrain_velocities(System& s);
// The same for forces or moves with equal weights.
void project(const System& s, std::vector<Vec3>& f);
// sum r_a g_a of the constraint forces g that belong to forces f and the
// velocities of s: like the forces, a function of the momentary state.
Vec3 constraint_virial(const System& s, const std::vector<Vec3>& f);

}  // namespace md
