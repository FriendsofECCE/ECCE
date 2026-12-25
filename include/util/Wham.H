#ifndef WHAM_H
#define WHAM_H

#include <string>
#include <vector>

//  Umbrella sampling: what a window's pull data say about it, and the weighted
//  histogram analysis (WHAM) of all windows with an error from blocks.
//  Distances in nm, times in ps, energies in kJ/mol unless a name says kT.
namespace Wham {

struct Series {
  std::vector<double> t, v;
};

//  The first two columns of an .xvg table; a last line cut short is dropped.
//  False if it is no table of numbers.
bool readTable(const std::string& text, Series& out);

//  The spring as the run's settings give it; NaN where they do not.
struct Settings {
  double k, centre, rate;
  bool   startFromGrompp;
  Settings();
};

struct Drift {
  bool   known;
  double mean, spread, shift, time;
  Drift() : known(false), mean(0), spread(0), shift(0), time(0) {}
};

struct Window {
  enum State { OK, NODATA, MOVES, NOSPRING_FORCES, NOSPRING_NODISTANCE, TOOSHORT };
  State  state;
  Drift  drift;
  double k, centre, dt, length;
  std::vector<double> x;
  std::vector<int>    bin;
  double tau;
  int    blocks;
  bool   isShort;
  Window() : state(OK), k(0), centre(0), dt(0), length(0), tau(0), blocks(0), isShort(false) {}
};

//  Mean, spread and the shift of the mean from the first half to the second.
Drift drift(const Series& x, double begin);

//  x: distances, f: forces; either may be empty.
Window window(const Series& x, const Series& f, const Settings& s, double begin);

//  Integrated correlation time, summed as far as five times itself.
double correlationTime(const std::vector<double>& x, double dt);

struct Options {
  int      bins, bootstraps, minBlocks, maxBlocks;
  double   kT, blockTaus;
  unsigned long long seed;
  Options() : bins(200), bootstraps(100), minBlocks(5), maxBlocks(50), kT(2.5), blockTaus(10), seed(1146) {}
};

struct Result {
  double lo, hi, change;                         // change: the last step, kT
  std::vector<double> mid, pmf, f;               // pmf and f in kT; NaN: no data
  std::vector<std::vector<double> > counts;      // windows x bins
  std::vector<std::vector<double> > replicas;    // PMFs in kT; empty: too few data
};

//  All windows must be OK.  False if the distance never changes.
bool solve(std::vector<Window>& windows, const Options& o, Result& r);

}

#endif
