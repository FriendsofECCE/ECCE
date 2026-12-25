#include "RateBox.H"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <locale>
#include <sstream>

using std::string;
using std::vector;

namespace {

string f(const char *fmt, double v)
{
  char b[64];
  snprintf(b, sizeof b, fmt, v);
  return b;
}

string unitOf(const string& u) { return u.empty() ? string() : " " + u; }

// The box has room for one temperature: of a range, the one nearest 298.15 K.
string boxTemperature(const string& spec)
{
  double low, high, step;
  if (!rateRange(spec, low, high, step)) return spec;
  const double last = std::floor((high - low) / step + 1e-9);
  const double i = std::min(last, std::max(0.0, std::floor((298.15 - low) / step + 0.5)));
  std::ostringstream o;
  o.imbue(std::locale::classic());
  o.precision(10);
  o << low + i * step;
  return o.str();
}

}  // namespace

// Shown as 7.971 × 10⁷ rather than 7.971e+07; plain digits for moderate values.
string rateNum(double v)
{
  if (std::isnan(v)) return "-";
  if (v == 0 || (std::fabs(v) >= 0.01 && std::fabs(v) < 1e4)) return f("%.4g", v);
  const char *sup[] = {"\xE2\x81\xB0", "\xC2\xB9", "\xC2\xB2", "\xC2\xB3", "\xE2\x81\xB4",
                       "\xE2\x81\xB5", "\xE2\x81\xB6", "\xE2\x81\xB7", "\xE2\x81\xB8", "\xE2\x81\xB9"};
  const string e = f("%.3e", v);
  const size_t at = e.find('e');
  int x = atoi(e.c_str() + at + 1);
  string out = e.substr(0, at) + " \xC3\x97 10";
  if (x < 0) { out += "\xE2\x81\xBB"; x = -x; }
  for (char c : std::to_string(x)) out += sup[c - '0'];
  return out;
}

bool rateRequest(const vector<KeyStep>& steps, RateRequest& req, string& waiting)
{
  const KeyStep *re = 0, *ts = 0, *pr = 0;
  for (const KeyStep& s : steps) {
    if (s.keyRole == "reactant" && !re) re = &s;
    else if (s.keyRole == "ts" && !ts) ts = &s;
    else if (s.keyRole == "product" && !pr) pr = &s;
  }
  if (!re || !ts) return false;
  vector<string> missing;
  auto path = [&](const KeyStep *s, const char *role) {
    if (!s) return string();
    if (!s->complete || !s->term.state.problem.empty()) {
      missing.push_back(string(role) + " " + s->name);
      return string();
    }
    const string p = rateLocalPath(s->url);
    if (p.empty()) missing.push_back(string(role) + " " + s->name + " (a server calculation)");
    return p;
  };
  req.reactants = vector<string>(1, path(re, "reactant"));
  req.ts = path(ts, "TS");
  req.products.clear();
  if (pr) req.products.push_back(path(pr, "product"));
  if (!missing.empty()) {
    waiting = "Waiting for ";
    for (size_t i = 0; i < missing.size(); i++)
      waiting += (i ? ", " : "") + missing[i];
    waiting += " to finish with frequencies.";
  }
  return true;
}

RateBoxResult rateBox(const vector<KeyStep>& steps, const string& temperature,
                      const string& treatment, const string& standardState)
{
  RateBoxResult b;
  RateRequest req;
  req.temperatures = boxTemperature(temperature);
  req.treatment = treatment;
  req.standardState = standardState;
  string waiting;
  b.applicable = rateRequest(steps, req, waiting);
  if (!b.applicable) return b;
  b.level = thermoTreatmentLabel(treatment) + ", " + (standardState == "1M" ? "1 M" : "1 atm") + " standard state";
  if (!waiting.empty()) { b.note = waiting; return b; }
  b.data = runRate(req);
  if (!b.data.ok) { b.note = b.data.error; return b; }
  b.ready = true;
  const RateRow& r = b.data.rows[0];
  const RateResult& d = b.data;
  const string u = unitOf(d.unit);
  b.rows.push_back({"\xCE\x94G\xE2\x80\xA1 at " + f("%.2f", r.T) + " K", f("%.2f", r.dG) + " kJ/mol"});
  b.rows.push_back({"k (TST)", rateNum(r.k) + u});
  b.rows.push_back({"\xCE\xBA Wigner  " + f("%.3f", r.kappaWigner), "k " + rateNum(r.kWigner) + u});
  b.rows.push_back({"\xCE\xBA Eckart  " + (std::isnan(r.kappaEckart) ? string("-")
                                                                     : f("%.3f", r.kappaEckart)),
                    "k " + rateNum(r.kEckart) + u});
  if (d.hasProduct) {
    b.rows.push_back({"k reverse (Eckart)", rateNum(r.kRevEckart) + unitOf(d.unitReverse)});
    b.rows.push_back({"K (equilibrium)", rateNum(r.Keq)});
  }
  for (const string& n : d.notes) b.note += (b.note.empty() ? "" : " ") + n + ".";
  return b;
}

string RateBoxResult::text() const
{
  if (!applicable) return "";
  string t = "Rate\n";
  if (!level.empty()) t += level + "\n";
  for (size_t i = 0; i < rows.size(); i++) t += rows[i].first + ": " + rows[i].second + "\n";
  if (!note.empty()) t += note + "\n";
  return t;
}

bool rateRange(const string& spec, double& low, double& high, double& step)
{
  std::istringstream in(spec);
  in.imbue(std::locale::classic());
  double a, b, c;
  char x, y;
  if (!(in >> a >> x >> b >> y >> c) || x != ':' || y != ':' || !(in >> std::ws).eof()) return false;
  if (a <= 0 || b < a || c <= 0) return false;
  low = a; high = b; step = c;
  return true;
}

string rateMethodName(const string& method)
{
  return method == "TST" ? "no tunnelling" : method;
}

vector<string> rateTableHeads(const RateResult& r)
{
  const string u = "\n" + r.unit;
  vector<string> h = {"T\nK", "k, no tunnelling" + u, "k, Wigner" + u, "k, Eckart" + u,
                      "\xCE\x94G\xE2\x80\xA1\nkJ/mol"};
  if (r.hasProduct) {
    h.push_back("K\n(equilibrium)");
    h.push_back("k reverse, Eckart\n" + r.unitReverse);
  }
  return h;
}

vector<vector<string> > rateTableRows(const RateResult& r)
{
  vector<vector<string> > t;
  for (const RateRow& w : r.rows) {
    vector<string> c = {f("%.2f", w.T), rateNum(w.k), rateNum(w.kWigner), rateNum(w.kEckart),
                        f("%.2f", w.dG)};
    if (r.hasProduct) {
      c.push_back(rateNum(w.Keq));
      c.push_back(rateNum(w.kRevEckart));
    }
    t.push_back(c);
  }
  return t;
}

string rateFitsText(const RateResult& r)
{
  string t;
  if (r.fits.empty()) t = "No fit: it needs two or more temperatures with a rate constant at each.\n";
  else t = "Fits to k from " + f("%g", r.rows.front().T) + " to " + f("%g", r.rows.back().T) +
           " K: Arrhenius (Ea, A) and Eyring (\xCE\x94H\xE2\x80\xA1, \xCE\x94S\xE2\x80\xA1)\n";
  for (const RateFit& x : r.fits)
    t += rateMethodName(x.method) + ": Ea = " + f("%.2f", x.Ea) + " kJ/mol, A = " + rateNum(x.A) +
         unitOf(r.unit) + ", \xCE\x94H\xE2\x80\xA1 = " + f("%.2f", x.dH) +
         " kJ/mol, \xCE\x94S\xE2\x80\xA1 = " + f("%.2f", x.dS) + " J/(mol K)\n";
  t += thermoTreatmentLabel(r.treatment) + ", " + (r.standardState == "1M" ? "1 M" : "1 atm") +
       " standard state\n";
  for (const string& n : r.notes) t += n + "\n";
  return t;
}
