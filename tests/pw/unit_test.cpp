// ecce-pw library: form factors against closed forms on a made-up Gaussian
// pseudopotential (written as UPF and read back), against high-order
// quadrature on the bundled files, and the refusal of files it cannot use.
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>

#include "formfactor.hpp"
#include "projection.hpp"
#include "radial.hpp"

using namespace pw;
static const double pi = std::acos(-1.0);

static int failures = 0;
static void check(const std::string& what, double error, double limit) {
  const bool ok = error <= limit;           // false for NaN
  std::printf("%-4s %-66s %.2e (limit %.0e)\n", ok ? "ok" : "FAIL", what.c_str(), error, limit);
  if (!ok) ++failures;
}
static void truth(const std::string& what, bool ok) {
  std::printf("%-4s %s\n", ok ? "ok" : "FAIL", what.c_str());
  if (!ok) ++failures;
}

// --- a pseudopotential whose transforms are known ---------------------------
static const double Z = 4, B = 1.3, C = 2.5, RHO = 0.7, CORE = 3.0, NCORE = 1.7;
static const double A[4] = {1.1, 1.4, 1.7, 2.0};     // beta_l = r^l exp(-A_l r^2)

static std::string gaussianUpf(bool logMesh) {
  const int n = logMesh ? 1201 : 1200;               // odd and even point counts
  std::vector<double> r(n), rab(n);
  for (int i = 0; i < n; ++i) {
    r[i] = logMesh ? 1e-5 * std::exp(0.0117 * i) : 0.01 * i;
    rab[i] = logMesh ? 0.0117 * r[i] : 0.01;
  }
  auto block = [&](const std::string& tag, const std::string& attributes, const std::function<double(double)>& f) {
    std::string s = "<" + tag + " " + attributes + ">\n";
    char b[40];
    for (int i = 0; i < n; ++i) { std::snprintf(b, sizeof b, " %.16E", f(r[i])); s += b; }
    return s + "\n</" + tag + ">\n";
  };
  std::string s = "<UPF version=\"2.0.1\">\n<PP_INFO> 1 < 2 & free text <PP_INPUTFILE></PP_INPUTFILE></PP_INFO>\n<!-- x -->\n"
      "<PP_HEADER element=\"Si\" pseudo_type=\"NC\" relativistic=\"scalar\" is_ultrasoft=\"F\" is_paw=\".false.\"\n"
      " is_coulomb='F' has_so=\"F\" core_correction=\"T\" functional=\"SLA  PW   PBX  PBC\" z_valence=\"  4.0D+00\"\n"
      " mesh_size=\" " + std::to_string(n) + "\" number_of_wfc=\"1\" number_of_proj=\"4\"/>\n<PP_MESH>\n";
  s += "<PP_R>"; char b[40];
  for (double x : r) { std::snprintf(b, sizeof b, " %.16E", x); s += b; }
  s += "</PP_R>\n<PP_RAB>";
  for (double x : rab) { std::snprintf(b, sizeof b, " %.16E", x); s += b; }
  s += "</PP_RAB>\n</PP_MESH>\n";
  // Rydberg in the file: twice the Hartree values.
  s += block("PP_LOCAL", "type=\"real\"", [](double x) {
    return 2 * ((x > 0 ? -Z * std::erf(B * x) / x : -Z * B * 2 / std::sqrt(pi)) + C * std::exp(-x * x)); });
  s += "<PP_NONLOCAL>\n";
  for (int l = 0; l < 4; ++l)
    s += block("PP_BETA." + std::to_string(l + 1), "angular_momentum=\"" + std::to_string(l) + "\"",
               [l](double x) { return std::pow(x, l + 1) * std::exp(-A[l] * x * x); });
  s += "<PP_DIJ> 2 0 0 0  0 4 0 0  0 0 -6 0  0 0 0 8 </PP_DIJ>\n</PP_NONLOCAL>\n<PP_PSWFC>\n";
  s += block("PP_CHI.1", "l=\"0\" occupation=\"2.0\" label=\"3S\"", [](double x) {
    return x * 2 * std::pow(8 / pi, 0.25) * std::exp(-x * x); });  // normalised for exponent 1
  s += "</PP_PSWFC>\n";
  s += block("PP_NLCC", "", [](double x) { return NCORE * std::pow(CORE / pi, 1.5) * std::exp(-CORE * x * x); });
  s += block("PP_RHOATOM", "", [](double x) {
    return 4 * pi * x * x * Z * std::pow(RHO / pi, 1.5) * std::exp(-RHO * x * x); });
  return s + "</UPF>\n";
}

static void closedForms(bool logMesh) {
  const std::string m = logMesh ? " (log mesh)" : " (even mesh)";
  const Pseudopotential p = parseUpf(gaussianUpf(logMesh), "gaussian");
  const FormFactors f(p);
  truth("header" + m, p.element == "Si" && p.zValence == 4 && p.functional == Functional::PBE && p.coreCorrection);
  truth("D in Hartree" + m, p.dij(0, 0) == 1 && p.dij(2, 2) == -3 && p.dij(0, 1) == 0);
  double el = 0, eb = 0, er = 0, ec = 0, eo = 0;
  for (double q = 0.05; q <= 20; q += 0.35) {
    const double loc = -4 * pi * Z / (q * q) * std::exp(-q * q / (4 * B * B)) + C * std::pow(pi, 1.5) * std::exp(-q * q / 4);
    el = std::max(el, std::fabs(f.local(q) - loc));
    for (int l = 0; l < 4; ++l)
      eb = std::max(eb, std::fabs(f.projector(l, q) - std::pow(pi, 1.5) * std::pow(q, l) * std::exp(-q * q / (4 * A[l])) /
                                                          (std::pow(2, l) * std::pow(A[l], l + 1.5))));
    er = std::max(er, std::fabs(f.rhoAtom(q) - Z * std::exp(-q * q / (4 * RHO))));
    ec = std::max(ec, std::fabs(f.rhoCore(q) - NCORE * std::exp(-q * q / (4 * CORE))));
    eo = std::max(eo, std::fabs(f.orbital(0, q) - 2 * std::pow(8 / pi, 0.25) * std::pow(pi, 1.5) * std::exp(-q * q / 4)));
  }
  // The log mesh has its points 0.1 bohr apart where the functions end.
  const double limit = logMesh ? 1e-7 : 1e-9;
  check("local potential, q 0.05 to 20" + m, el, limit);
  check("projectors s p d f" + m, eb, limit);
  check("atomic density" + m, er, limit);
  check("core density" + m, ec, limit);
  check("atomic orbital" + m, eo, limit);
  const double zero = pi * Z / (B * B) + C * std::pow(pi, 1.5);
  check("G = 0 term of the local potential" + m, std::fabs(f.localZero() - zero), limit);
  check("electrons of the atomic density" + m, std::fabs(f.rhoAtom(0) - Z), limit);
}

// --- the bundled files against another quadrature ---------------------------
// Six-point Lagrange interpolation of the tabulated function and five
// Gauss-Legendre points per interval: shares nothing with Simpson's rule.
static double precise(const std::vector<double>& r, const std::vector<double>& f, std::size_t n,
                      const std::function<double(double)>& kernel) {
  static const double x[5] = {-0.9061798459386640, -0.5384693101056831, 0, 0.5384693101056831, 0.9061798459386640};
  static const double w[5] = {0.2369268850561891, 0.4786286704993665, 0.5688888888888889, 0.4786286704993665, 0.2369268850561891};
  long double sum = 0;
  for (std::size_t i = 0; i + 1 < n; ++i) {
    const std::size_t s = std::min(i < 2 ? 0 : i - 2, n - 6);
    const double h = 0.5 * (r[i + 1] - r[i]), c = 0.5 * (r[i + 1] + r[i]);
    for (int g = 0; g < 5; ++g) {
      const double t = c + h * x[g];
      long double v = 0;
      for (std::size_t a = s; a < s + 6; ++a) {
        long double y = f[a];
        for (std::size_t b = s; b < s + 6; ++b) if (b != a) y *= (t - r[b]) / (r[a] - r[b]);
        v += y;
      }
      sum += w[g] * h * v * kernel(t);
    }
  }
  return static_cast<double>(sum);
}

static double bessel(int l, double x) {   // by its integral: 1/2 int P_l(t) cos or sin(xt) dt
  long double s = 0;
  const int n = 20000;
  for (int i = 0; i <= n; ++i) {
    const double t = static_cast<double>(i) / n;
    const double P[4] = {1, t, 1.5 * t * t - 0.5, 2.5 * t * t * t - 1.5 * t};
    const double v = P[l] * (l % 2 ? std::sin(x * t) : std::cos(x * t));
    s += v * (i == 0 || i == n ? 1 : i % 2 ? 4 : 2);
  }
  return static_cast<double>(s / (3.0L * n)) * (l == 2 || l == 3 ? -1 : 1);
}

static void bundled(const std::string& path) {
  const Pseudopotential p = readUpf(path);
  const FormFactors f(p);
  const std::string e = path.substr(path.find_last_of('/', path.find_last_of('/') - 1) + 1);
  const std::size_t n = p.r.size();
  std::size_t nl = 0;
  while (nl < n && p.r[nl] <= 10 + 1e-9) ++nl;
  if (nl % 2 == 0) --nl;
  std::vector<double> loc(n), lim(n), core(n), beta(n);
  for (std::size_t i = 0; i < n; ++i) loc[i] = p.r[i] * p.vlocal[i] + p.zValence * std::erf(p.r[i]);
  for (std::size_t i = 0; i < n; ++i) lim[i] = p.r[i] * p.vlocal[i] + p.zValence;
  double el = 0, eb = 0, er = 0, ec = 0;
  std::vector<double> size(p.projectors.size(), 1e-30), off(size.size());
  for (double q : {0.01, 0.7, 2.3, 6.1, 13.0, 19.0}) {
    el = std::max(el, std::fabs(f.localShort(q) - 4 * pi * precise(p.r, loc, nl, [q](double r) { return std::sin(q * r) / q; })));
    er = std::max(er, std::fabs(f.rhoAtom(q) - precise(p.r, p.rhoAtom, n, [q](double r) { return std::sin(q * r) / (q * r); })));
    if (p.coreCorrection)
      ec = std::max(ec, std::fabs(f.rhoCore(q) - 4 * pi * precise(p.r, p.rhoCore, n, [q](double r) { return r * std::sin(q * r) / q; })));
    for (std::size_t i = 0; i < p.projectors.size(); ++i) {
      const int l = p.projectors[i].l;
      const double got = f.projector(i, q), ref = 4 * pi * precise(p.r, p.projectors[i].rbeta, n,
          [q, l](double r) { return r * sphericalBessel(l, q * r); });
      size[i] = std::max(size[i], std::fabs(ref));
      off[i] = std::max(off[i], std::fabs(got - ref));
    }
  }
  for (std::size_t i = 0; i < off.size(); ++i) eb = std::max(eb, off[i] / size[i]);
  check(e + " local, short-range part", el, 1e-5);
  // The files end each projector with a kink between two mesh points, so no
  // rule is better than about 2e-6 of the largest value.
  check(e + " projectors, relative", eb, 5e-6);
  check(e + " atomic density", er, 1e-6);
  check(e + " core density", ec, 1e-5);
  // The G = 0 term straight from r (r V + Z), and as the limit of small q.
  const double zero = 4 * pi * precise(p.r, lim, nl, [](double r) { return r; });
  check(e + " G = 0 term, direct", std::fabs(f.localZero() - zero), 1e-5);
  const double q = 1e-3;
  check(e + " G = 0 term, limit", std::fabs(f.local(q) + 4 * pi * p.zValence / (q * q) - f.localZero()), 1e-3);
  check(e + " electrons of the atomic density", std::fabs(f.rhoAtom(0) - p.zValence), 1e-5);
  for (std::size_t i = 0; i < p.projectors.size(); ++i)
    if (p.projectors[i].l > 0 && f.projector(i, 0) != 0) truth(e + " projector l > 0 vanishes at q = 0", false);
}

// --- files it must not take -------------------------------------------------
static std::string swap(std::string s, const std::string& from, const std::string& to) {
  const std::size_t p = s.find(from);
  if (p == std::string::npos) { truth("test text '" + from + "' found", false); return s; }
  return s.replace(p, from.size(), to);
}
static void refused(const std::string& what, const std::string& text, const std::string& says) {
  std::string message = "(accepted)";
  try { parseUpf(text, "file"); } catch (const Error& e) { message = e.what(); }
  const bool ok = message.find(says) != std::string::npos;
  truth("refused: " + what + ": " + message.substr(0, 110), ok);
}

static void degenerateSets() {
  const auto means = [](const std::vector<double>& e) {
    Eigen::MatrixXd share(1, static_cast<Eigen::Index>(e.size()));
    for (Eigen::Index i = 0; i < share.cols(); ++i) share(0, i) = static_cast<double>(1 << i);
    meanOfDegenerate(Eigen::Map<const Eigen::VectorXd>(e.data(), share.cols()), share);
    return share;
  };
  const auto same = [](const Eigen::MatrixXd& a, const std::vector<double>& b) {
    double worst = 0;
    for (std::size_t i = 0; i < b.size(); ++i) worst = std::max(worst, std::fabs(a(0, static_cast<Eigen::Index>(i)) - b[i]));
    return worst;
  };
  check("a pair and a triple of one energy get their means", same(means({0, 1e-9, .1, .1, .1 + 1e-9}), {1.5, 1.5, 28. / 3, 28. / 3, 28. / 3}), 1e-14);
  // Each within 1e-5 of the next, but 28e-6 from the first to the last.
  check("a row of close levels is not one set, and a pair stays together", same(means({0, 9e-6, 9e-6 + 1e-10, 18.5e-6, 27.7e-6}), {7. / 3, 7. / 3, 7. / 3, 12, 12}), 1e-14);
}

int main(int argc, char** argv) {
  degenerateSets();
  double e = 0;
  for (int l = 0; l < 4; ++l)
    for (double x : {0.0, 1e-4, 0.3, l + 0.999, l + 1.001, 7.7, 40.0}) e = std::max(e, std::fabs(sphericalBessel(l, x) - bessel(l, x)));
  check("spherical Bessel functions", e, 1e-13);
  closedForms(false);
  closedForms(true);

  const std::string g = gaussianUpf(false);
  refused("ultrasoft", swap(g, "is_ultrasoft=\"F\"", "is_ultrasoft=\"T\""), "ultrasoft");
  refused("PAW", swap(g, "pseudo_type=\"NC\"", "pseudo_type=\"PAW\""), "PAW");
  refused("semilocal", swap(g, "pseudo_type=\"NC\"", "pseudo_type=\"SL\""), "norm-conserving");
  refused("spin-orbit", swap(g, "has_so=\"F\"", "has_so=\"T\""), "fully relativistic");
  refused("Coulomb", swap(g, "is_coulomb='F'", "is_coulomb='T'"), "Coulomb");
  refused("version 1", "<PP_INFO>\n</PP_INFO>\n<PP_HEADER>\n 0\n</PP_HEADER>\n", "version 1");
  refused("not UPF", "hello", "not a UPF file");
  refused("empty", "", "not a UPF file");
  refused("later version", swap(g, "2.0.1", "3.0"), "version 3.0");
  refused("cut off", g.substr(0, g.size() / 2), "cut off");
  refused("closing tag lost", swap(g, "</PP_R>", ""), "closes <PP_R>");
  refused("array too short", swap(g, "mesh_size=\" 1200", "mesh_size=\" 1300"), "1300 expected");
  refused("nan", swap(g, "<PP_NLCC >\n", "<PP_NLCC >\n nan"), "not a number");
  refused("text in numbers", swap(g, "<PP_NLCC >\n", "<PP_NLCC >\n 0x10"), "not a number");
  refused("no density", swap(swap(g, "<PP_RHOATOM ", "<PP_OTHER "), "</PP_RHOATOM", "</PP_OTHER"), "PP_RHOATOM");
  refused("D not symmetric", swap(g, "<PP_DIJ> 2 0", "<PP_DIJ> 2 1"), "not symmetric");
  refused("D couples s and p", swap(g, "<PP_DIJ> 2 0 0 0  0", "<PP_DIJ> 2 1 0 0  1"), "different angular momentum");
  refused("wrong z_valence", swap(g, "4.0D+00", "6.0D+00"), "-Z/r");
  refused("projector g", swap(g, "angular_momentum=\"3\"", "angular_momentum=\"4\""), "s, p, d and f");
  std::string deep = "<UPF version=\"2.0.1\">";
  for (int i = 0; i < 100000; ++i) deep += "<a>";
  refused("deep nesting", deep, "too deeply");
  bool threw = false;
  try { FormFactors(parseUpf(g, "g")).localLong(0); } catch (const Error&) { threw = true; }
  truth("the long-range part has no value at q = 0", threw);

  if (argc > 1)
    for (const char* file : {"/pbe/H.upf", "/pbe/C.upf", "/pbe/Na.upf", "/pbe/Si.upf", "/pbe/Cl.upf", "/pbe/Cu.upf", "/lda/Si.upf"})
      bundled(std::string(argv[1]) + file);
  std::printf("%d failures\n", failures);
  return failures ? 1 : 0;
}
