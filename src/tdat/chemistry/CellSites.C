#include "tdat/CellSites.H"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace std;

namespace CellSites {

static double det(const double m[3][3])
{
  return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1])
       - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])
       + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
}

bool toFractional(const double b[3][3], const double r[3], double f[3])
{
  // r = f0 a + f1 b + f2 c, solved by Cramer's rule on the columns.
  const double d = det(b);
  if (fabs(d) < 1.0e-8) return false;
  for (int k = 0; k < 3; k++) {
    double m[3][3];
    for (int i = 0; i < 3; i++)
      for (int j = 0; j < 3; j++) m[i][j] = (i == k) ? r[j] : b[i][j];
    f[k] = det(m) / d;
  }
  return true;
}

void toCartesian(const double b[3][3], const double f[3], double r[3])
{
  for (int j = 0; j < 3; j++) r[j] = f[0] * b[0][j] + f[1] * b[1][j] + f[2] * b[2][j];
}

static int gcd(int a, int b) { return b == 0 ? a : gcd(b, a % b); }

static string number(double v)
{
  char buf[32];
  snprintf(buf, sizeof buf, "%.3g", v);
  return buf;
}

Units formulaUnits(const vector<pair<string, double> >& atoms)
{
  Units u;
  //  A PDB file has two decimals: a corner atom's 1/8 is read as 0.12, and
  //  eight of them are 0.96.  Each such share may be off by 0.005.
  vector<double> slack;
  for (size_t i = 0; i < atoms.size(); i++) {
    double occ = atoms[i].second > 0 ? atoms[i].second : 1.0;
    const bool rounded = fabs(occ * 100 - floor(occ * 100 + 0.5)) < 1e-6 &&
                         fabs(occ * 4 - floor(occ * 4 + 0.5)) > 1e-6;
    size_t k = 0;
    while (k < u.counts.size() && u.counts[k].first != atoms[i].first) k++;
    if (k == u.counts.size()) {
      u.counts.push_back(make_pair(atoms[i].first, 0.0));
      slack.push_back(0.01);
    }
    u.counts[k].second += occ;
    if (rounded) slack[k] = std::min(0.2, slack[k] + 0.005);
  }
  if (u.counts.empty()) return u;

  u.whole = true;
  int g = 0;
  for (size_t k = 0; k < u.counts.size(); k++) {
    double c = u.counts[k].second;
    if (fabs(c - floor(c + 0.5)) > slack[k] || c < 0.5) u.whole = false;
    else g = gcd(g, (int)floor(c + 0.5));
  }
  if (u.whole) {
    u.z = g;
    for (size_t k = 0; k < u.counts.size(); k++) {
      int n = (int)floor(u.counts[k].second + 0.5) / g;
      u.reduced += u.counts[k].first + (n > 1 ? to_string(n) : "");
    }
    u.text = u.reduced + ", Z = " + to_string(u.z);
  } else {
    string s;
    for (size_t k = 0; k < u.counts.size(); k++)
      s += (k ? " " : "") + u.counts[k].first + number(u.counts[k].second);
    u.text = "per cell " + s + ": not a whole number of formula units";
  }
  return u;
}

}
