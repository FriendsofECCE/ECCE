#pragma once
// What the evaluators for the processor and for a graphics card share.
#include "evaluator.hpp"

namespace eccml {
void envelope(double r, double rc, double p, double& f, double& df);
void repulsion(const Model& m, int zi, int zj, double r, double& e, double& de);
double readout(const Readout& R, const Vec& x, Vec* grad);
}  // namespace eccml
