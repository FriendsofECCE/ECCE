// Units of ecce-md and every conversion constant it uses (CODATA 2018).
// kJ/mol, nm, ps, u, e, K: u nm^2/ps^2 is exactly 1 kJ/mol, so no factor
// appears in the equations of motion.
#pragma once
namespace md {
constexpr double kPi = 3.14159265358979323846;       // M_PI is not standard C++
constexpr double kBoltzmann = 8.314462618e-3;        // kJ/mol/K
constexpr double kCoulomb = 138.935458;              // kJ mol^-1 nm e^-2, 1/(4 pi eps0)
constexpr double kBarPerPressure = 16.6053906717;    // bar per kJ/mol/nm^3
constexpr double kDensity = 1.66053906660e-3;        // g/cm^3 per u/nm^3
}  // namespace md
