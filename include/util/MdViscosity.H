#ifndef MDVISCOSITY__H
#define MDVISCOSITY__H

#include <string>
#include <vector>

/**
 * Two properties from the fluctuations of a run at equilibrium (Green-Kubo),
 * by one integral with one plateau, check and error.
 *
 * Shear viscosity of a liquid at rest from the fluctuations of its pressure
 * tensor (Green-Kubo): V/kT times the integral of the autocorrelation of the
 * five independent components of the traceless symmetric tensor, xy, xz, yz,
 * (xx-yy)/2 and (2zz-xx-yy)/(2 sqrt 3), averaged.  The integral is read as its
 * mean between W and 2W; W is 10 times the running correlation time unless
 * given.  The slope of the squared Helfand moment over the same lags is the
 * check.  The error is the spread of 5 blocks of the run.  No wx.
 *
 * Thermal conductivity from the heat flux: 1/(V k T^2) times the integral of
 * the autocorrelation of its x, y and z components, averaged.  The flux is
 * the one of the whole box, energy times velocity, not divided by the volume.
 */

struct FluctuationSeries
{
   bool reduced = false;                 ///< Lennard-Jones units, k = 1
   std::vector<double> time;             ///< ps
   std::vector<double> volume;           ///< nm^3
   std::vector<double> temperature;      ///< K
};

struct PressureSeries : FluctuationSeries
{
   std::vector<double> p[6];             ///< bar: xx yy zz xy xz yz
};

struct HeatFluxSeries : FluctuationSeries
{
   std::vector<double> j[3];             ///< kJ/mol nm/ps: x y z
};

struct ViscosityOptions
{
   double from = 0, to = 1e30;           ///< ps
   double plateauFrom = 0, plateauTo = 0;   ///< ps; 0 = chosen
};

/** Of the viscosity or, in W/(m K), of the thermal conductivity. */
struct ViscosityResult
{
   int values = 0;
   double from = 0, to = 0, dt = 0;      ///< ps
   double volume = 0, temperature = 0;
   double plateauFrom = 0, plateauTo = 0;   ///< ps
   double decay = 0;                     ///< correlation time, ps
   double greenKubo = 0, einstein = 0;   ///< mPa s
   double error = -1;                    ///< -1: too short for blocks
   std::vector<double> lag, running, correlation;   ///< ps, mPa s, 1 at lag 0
   std::vector<std::string> warnings;
};

/** Lines "time volume temperature xx yy zz xy xz yz"; a first line "reduced". */
bool readPressureSeries(const std::string& path, PressureSeries& out, std::string& error);
/** Lines "time volume temperature x y z"; a first line "reduced". */
bool readHeatFluxSeries(const std::string& path, HeatFluxSeries& out, std::string& error);

bool shearViscosity(const PressureSeries& series, const ViscosityOptions& opt,
                    ViscosityResult& out, std::string& error);
bool thermalConductivity(const HeatFluxSeries& series, const ViscosityOptions& opt,
                         ViscosityResult& out, std::string& error);

#endif
