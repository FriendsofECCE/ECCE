#include "util/Latent.H"
#include "util/ParallelFor.H"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>

namespace Latent {

namespace {

const double kEps = std::numeric_limits<double>::epsilon();

double dot(const double* a, const double* b, int n)
{
  double s[4] = {0, 0, 0, 0};
  int i = 0;
  for (; i + 4 <= n; i += 4)
    for (int k = 0; k < 4; k++) s[k] += a[i + k] * b[i + k];
  double sum = (s[0] + s[1]) + (s[2] + s[3]);
  for (; i < n; i++) sum += a[i] * b[i];
  return sum;
}

void add(double* a, double f, const double* b, int n)
{
  for (int i = 0; i < n; i++) a[i] += f * b[i];
}

Table transposed(const Table& a)
{
  Table t(a.cols, a.rows);
  for (int i = 0; i < a.rows; i++)
    for (int j = 0; j < a.cols; j++) t[j][i] = a[i][j];
  return t;
}

void meanAndSpread(const Row& y, double& mean, double& spread)
{
  mean = spread = 0;
  for (double v : y) mean += v / y.size();
  for (double v : y) spread += (v - mean) * (v - mean);
  spread = std::sqrt(spread / (y.size() - 1.0));
}

//  One-sided Jacobi: turns pairs of a's rows until all are orthogonal, and v's
//  rows with them.  Small directions keep their relative precision, which an
//  eigenvalue solver of a's square loses.
void orthogonalise(Table& a, Table& v)
{
  v = Table(a.rows, a.rows);
  for (int i = 0; i < a.rows; i++) v[i][i] = 1;
  for (int sweep = 0; sweep < 60; sweep++) {
    bool turned = false;
    for (int p = 0; p < a.rows; p++)
      for (int q = p + 1; q < a.rows; q++) {
        const double pp = dot(a[p], a[p], a.cols), qq = dot(a[q], a[q], a.cols), pq = dot(a[p], a[q], a.cols);
        if (!(std::fabs(pq) > 2 * kEps * std::sqrt(pp) * std::sqrt(qq))) continue;
        turned = true;
        const double z = (qq - pp) / (2 * pq);
        const double t = (z >= 0 ? 1 : -1) / (std::fabs(z) + std::sqrt(1 + z * z));
        const double c = 1 / std::sqrt(1 + t * t), s = c * t;
        for (Table* m : {&a, &v}) {
          double* x = (*m)[p];
          double* y = (*m)[q];
          for (int i = 0; i < m->cols; i++) {
            const double old = x[i];
            x[i] = c * old - s * y[i];
            y[i] = s * old + c * y[i];
          }
        }
      }
    if (!turned) return;
  }
}

//  Eigenvectors of the symmetric matrix a, as its rows, eigenvalues in d:
//  Householder's reduction to three diagonals, then QL with implicit shifts.
void eigen(Table& a, Row& d)
{
  const int n = a.rows;
  Row e(n, 0.0);
  d.assign(n, 0.0);
  Table reflect(n, n);                       // the reflections' vectors, unit length
  for (int k = n - 1; k > 1; k--) {
    //  clears row k left of the place beside the diagonal
    double* u = reflect[k];
    std::copy(a[k], a[k] + k, u);
    const double norm = std::sqrt(dot(u, u, k));
    e[k] = u[k - 1];
    const double beside = dot(u, u, k - 1);
    if (beside == 0) {
      std::fill(u, u + k, 0.0);
      continue;
    }
    const double g = u[k - 1] > 0 ? -norm : norm;
    e[k] = g;
    u[k - 1] -= g;
    const double len = std::sqrt(beside + u[k - 1] * u[k - 1]);
    for (int i = 0; i < k; i++) u[i] /= len;
    //  a := (1 - 2uu') a (1 - 2uu') on the first k rows; only the lower half is kept
    Row p(k, 0.0);
    for (int i = 0; i < k; i++) {
      p[i] += dot(a[i], u, i + 1);
      add(&p[0], u[i], a[i], i);
    }
    const double h = dot(&p[0], u, k);
    for (int i = 0; i < k; i++) p[i] = 2 * (p[i] - h * u[i]);
    for (int i = 0; i < k; i++) {
      add(a[i], -u[i], &p[0], i + 1);
      add(a[i], -p[i], u, i + 1);
    }
  }
  if (n > 1) e[1] = a[1][0];
  for (int i = 0; i < n; i++) d[i] = a[i][i];
  //  the product of the reflections, its columns as rows
  std::fill(a.v.begin(), a.v.end(), 0.0);
  for (int i = 0; i < n; i++) a[i][i] = 1;
  for (int k = 2; k < n; k++)
    for (int i = 0; i < k; i++) add(a[i], -2 * dot(a[i], reflect[k], k), reflect[k], k);

  for (int i = 1; i < n; i++) e[i - 1] = e[i];
  e[n - 1] = 0;
  for (int l = 0; l < n; l++) {
    for (int turns = 0;; turns++) {
      int m = l;
      for (; m < n - 1; m++)
        if (std::fabs(e[m]) <= kEps * (std::fabs(d[m]) + std::fabs(d[m + 1]))) break;
      if (m == l) break;
      if (turns == 200) throw std::runtime_error("the principal components did not converge");
      double g = (d[l + 1] - d[l]) / (2 * e[l]), r = std::hypot(g, 1.0);
      g = d[m] - d[l] + e[l] / (g + (g >= 0 ? r : -r));
      double s = 1, c = 1, p = 0;
      int i = m - 1;
      for (; i >= l; i--) {
        const double f = s * e[i], b = c * e[i];
        e[i + 1] = r = std::hypot(f, g);
        if (r == 0) {
          d[i + 1] -= p;
          e[m] = 0;
          break;
        }
        s = f / r;
        c = g / r;
        g = d[i + 1] - p;
        r = (d[i] - g) * s + 2 * c * b;
        d[i + 1] = g + (p = s * r);
        g = c * r - b;
        double* x = a[i];
        double* y = a[i + 1];
        for (int k = 0; k < n; k++) {
          const double old = y[k];
          y[k] = s * x[k] + c * old;
          x[k] = c * x[k] - s * old;
        }
      }
      if (r == 0 && i >= l) continue;
      d[l] -= p;
      e[l] = g;
      e[m] = 0;
    }
  }
}

//  Wold's scheme leaves elements out in a diagonal pattern; where the number of
//  columns is a multiple of the groups that would be whole columns, so it moves
//  on by one per row.
int groupOf(int i, int j, int cols, int groups)
{
  return static_cast<int>((static_cast<long long>(i) * (cols + (cols % groups == 0 ? 1 : 0)) + j) % groups);
}

//  Squares of the prediction error of the elements of group g with a components:
//  the unknown elements are replaced by the model's values until they settle.
//  turned: x has the molecules as columns.
double leftOut(const Table& x, bool turned, int a, int groups, int g)
{
  const int most = 500;
  const double settled = 1e-9;
  Table z = x;
  std::vector<std::vector<int> > held(x.rows);
  for (int i = 0; i < x.rows; i++)
    for (int j = 0; j < x.cols; j++)
      if ((turned ? groupOf(j, i, x.rows, groups) : groupOf(i, j, x.cols, groups)) == g) {
        held[i].push_back(j);
        z[i][j] = 0;
      }
  const int m = x.cols;
  Table square(m, m), proj(x.rows, a);
  Row d;
  std::vector<int> order(m);
  double sum = 0;
  for (int turn = 0; turn < most; turn++) {
    std::fill(square.v.begin(), square.v.end(), 0.0);
    for (int i = 0; i < x.rows; i++)
      for (int j = 0; j < m; j++) add(square[j], z[i][j], z[i], j + 1);
    eigen(square, d);
    for (int j = 0; j < m; j++) order[j] = j;
    std::partial_sort(order.begin(), order.begin() + a, order.end(), [&](int p, int q) { return d[p] > d[q]; });
    double change = 0;
    sum = 0;
    for (int i = 0; i < x.rows; i++) {
      Row t(a);
      for (int c = 0; c < a; c++) t[c] = dot(z[i], square[order[c]], m);
      for (int j : held[i]) {
        double v = 0;
        for (int c = 0; c < a; c++) v += t[c] * square[order[c]][j];
        change = std::max(change, std::fabs(v - z[i][j]));
        z[i][j] = v;
        sum += (x[i][j] - v) * (x[i][j] - v);
      }
    }
    if (change < settled) break;
  }
  return sum;
}

Table leftOver(const Table& x, const Table& scores, const Table& loadings)
{
  Table e = x, rest(scores.cols, x.rows);
  for (int a = 0; a < scores.cols; a++)
    for (int i = 0; i < x.rows; i++) {
      for (int j = 0; j < x.cols; j++) e[i][j] -= scores[i][a] * loadings[j][a];
      rest[a][i] = dot(e[i], e[i], x.cols);
    }
  return rest;
}

//  weights, scores and loadings row by row, a component each
struct Nipals {
  int a;
  Table w, t, p, star, coef;
  Row q;
};

Nipals nipals(const Table& x, const Row& y, int most)
{
  const int n = x.rows, k = x.cols;
  Table e = x;
  Row f = y;
  Nipals m;
  m.a = 0;
  m.w = m.p = m.star = m.coef = Table(most, k);
  m.t = Table(most, n);
  for (; m.a < most; m.a++) {
    double* w = m.w[m.a];
    double* t = m.t[m.a];
    double* p = m.p[m.a];
    for (int i = 0; i < n; i++) add(w, f[i], e[i], k);
    const double len = std::sqrt(dot(w, w, k));
    if (!(len >= 1e-12)) break;
    for (int j = 0; j < k; j++) w[j] /= len;
    for (int i = 0; i < n; i++) t[i] = dot(e[i], w, k);
    const double tt = dot(t, t, n);
    if (!(tt >= 1e-12)) break;
    for (int i = 0; i < n; i++) add(p, t[i] / tt, e[i], k);
    const double q = dot(&f[0], t, n) / tt;
    for (int i = 0; i < n; i++) {
      add(e[i], -t[i], p, k);
      f[i] -= q * t[i];
    }
    m.q.push_back(q);
    //  w* = w (p'w)^-1; p'w is upper triangular with ones on the diagonal
    double* s = m.star[m.a];
    std::copy(w, w + k, s);
    for (int b = 0; b < m.a; b++) add(s, -dot(m.p[b], w, k), m.star[b], k);
    double* c = m.coef[m.a];
    if (m.a) std::copy(m.coef[m.a - 1], m.coef[m.a - 1] + k, c);
    add(c, q, s, k);
  }
  return m;
}

Row standardised(const Row& y, double& mean, double& spread)
{
  meanAndSpread(y, mean, spread);
  if (!(spread > 0)) spread = 1;
  Row out(y);
  for (double& v : out) v = (v - mean) / spread;
  return out;
}

Table firstRows(const Table& a, int rows)
{
  Table t(rows, a.cols);
  std::copy(a.v.begin(), a.v.begin() + t.v.size(), t.v.begin());
  return t;
}

//  The rows of one cross-validation group, scaled by the rows that stay.
struct Fold {
  std::vector<int> in, out;
  Scaled train;
  Table  test;
};

std::vector<Fold> folds(const Table& x, Scaling s, int groups)
{
  std::vector<Fold> all;
  for (int g = 0; g < groups; g++) {
    Fold f;
    for (int i = 0; i < x.rows; i++) (i % groups == g ? f.out : f.in).push_back(i);
    if (f.in.empty() || f.out.empty()) continue;
    Table a(static_cast<int>(f.in.size()), x.cols);
    for (int i = 0; i < a.rows; i++) std::copy(x[f.in[i]], x[f.in[i]] + x.cols, a[i]);
    f.train = scaled(a, s);
    f.test = Table(static_cast<int>(f.out.size()), x.cols);
    for (int i = 0; i < f.test.rows; i++)
      for (int j = 0; j < x.cols; j++)
        f.test[i][j] = (x[f.out[i]][j] - f.train.mean[j]) / f.train.scale[j];
    all.push_back(std::move(f));
  }
  return all;
}

//  Predictions of the fold's rows with 1..most components, into their rows of out.
void predictFold(const Fold& f, const Row& y, int most, Table& out)
{
  Row known;
  for (int i : f.in) known.push_back(y[i]);
  double mean, spread;
  const Row ys = standardised(known, mean, spread);
  const Nipals m = nipals(f.train.x, ys, most);
  for (int i = 0; i < f.test.rows; i++)
    for (int a = 0; a < most; a++) {
      const int have = std::min(a + 1, m.a);
      out[f.out[i]][a] = have ? dot(f.test[i], m.coef[have - 1], f.test.cols) * spread + mean : mean;
    }
}

}

Scaled scaled(const Table& x, Scaling s)
{
  Scaled out;
  out.x = x;
  out.mean.assign(x.cols, 0.0);
  out.scale.assign(x.cols, 1.0);
  if (s == NONE) return out;
  Row spread(x.cols, 0.0);
  for (int i = 0; i < x.rows; i++) add(&out.mean[0], 1.0 / x.rows, x[i], x.cols);
  for (int i = 0; i < x.rows; i++)
    for (int j = 0; j < x.cols; j++) spread[j] += (x[i][j] - out.mean[j]) * (x[i][j] - out.mean[j]);
  for (int j = 0; j < x.cols; j++) {
    const double sd = std::sqrt(spread[j] / (x.rows - 1.0));
    const double by = s == UV ? sd : s == PARETO ? std::sqrt(sd) : 1.0;
    if (by > 0) out.scale[j] = by;
  }
  for (int i = 0; i < x.rows; i++)
    for (int j = 0; j < x.cols; j++) out.x[i][j] = (x[i][j] - out.mean[j]) / out.scale[j];
  return out;
}

Components pca(const Table& x, Scaling s, int most, int groups)
{
  Components c;
  c.data = scaled(x, s);
  const Table& xs = c.data.x;
  c.total = dot(&xs.v[0], &xs.v[0], static_cast<int>(xs.v.size()));
  //  the shorter side is turned: rows of `a` become the components times their size
  const bool wide = xs.cols > xs.rows;
  Table a = wide ? xs : transposed(xs), v;
  orthogonalise(a, v);
  Row squares(a.rows);
  std::vector<int> order(a.rows);
  for (int i = 0; i < a.rows; i++) {
    squares[i] = dot(a[i], a[i], a.cols);
    order[i] = i;
  }
  std::sort(order.begin(), order.end(), [&](int p, int q) { return squares[p] > squares[q]; });
  const double least = std::sqrt(squares[order[0]]) * kEps * 10 * std::max(xs.rows, xs.cols);
  int n = 0;
  while (n < std::min(most, a.rows) && std::sqrt(squares[order[n]]) > least) n++;
  c.scores = Table(xs.rows, n);
  c.loadings = Table(xs.cols, n);
  for (int k = 0; k < n; k++) {
    const double size = std::sqrt(squares[order[k]]);
    const double* big = a[order[k]];          // unit vectors along the longer side, times size
    const double* unit = v[order[k]];
    const double* load = wide ? big : unit;
    int top = 0;
    for (int j = 1; j < xs.cols; j++)
      if (std::fabs(load[j]) > std::fabs(load[top])) top = j;
    //  a component's sign is arbitrary
    const double sign = load[top] < 0 ? -1 : 1;
    for (int j = 0; j < xs.cols; j++) c.loadings[j][k] = sign * (wide ? big[j] / size : unit[j]);
    for (int i = 0; i < xs.rows; i++) c.scores[i][k] = sign * (wide ? unit[i] * size : big[i]);
    c.squares.push_back(squares[order[k]]);
  }
  c.rest = leftOver(xs, c.scores, c.loadings);
  if (groups > 1) {
    Row part(static_cast<size_t>(n) * groups);
    //  the shorter side decides the size of the eigenvalue problem
    const Table turned = wide ? transposed(xs) : xs;
    parallel(static_cast<int>(part.size()), [&](int i) {
      //  many components first: they take longest
      const int a1 = n - i / groups;
      part[static_cast<size_t>(a1 - 1) * groups + i % groups] = leftOut(turned, wide, a1, groups, i % groups);
    });
    c.press.assign(1, c.total);
    for (int k = 0; k < n; k++) {
      double sum = 0;
      for (int g = 0; g < groups; g++) sum += part[static_cast<size_t>(k) * groups + g];
      c.press.push_back(sum);
    }
  }
  return c;
}

Projection pls(const Table& x, const Row& y, Scaling s, int most, int groups)
{
  Projection r;
  r.data = scaled(x, s);
  const Row ys = standardised(y, r.yMean, r.yScale);
  const Nipals m = nipals(r.data.x, ys, most);
  r.weights = transposed(firstRows(m.w, m.a));
  r.scores = transposed(firstRows(m.t, m.a));
  r.loadings = transposed(firstRows(m.p, m.a));
  r.star = transposed(firstRows(m.star, m.a));
  r.coef = firstRows(m.coef, m.a);
  r.yLoadings = m.q;
  r.rest = leftOver(r.data.x, r.scores, r.loadings);
  if (groups > 1 && m.a) {
    r.crossed = Table(x.rows, m.a);
    const std::vector<Fold> all = folds(x, s, groups);
    parallel(static_cast<int>(all.size()), [&](int i) { predictFold(all[i], y, m.a, r.crossed); });
  }
  return r;
}

Chance permuted(const Table& x, const Row& y, Scaling s, int a, int groups, const std::vector<int>& orders)
{
  const int n = x.rows, models = static_cast<int>(orders.size() / n);
  const Table xs = scaled(x, s).x;
  const std::vector<Fold> all = folds(x, s, groups);
  Chance r;
  r.r2.resize(models);
  r.q2.resize(models);
  parallel(models, [&](int k) {
    Row yp(n);
    for (int i = 0; i < n; i++) yp[i] = y[orders[static_cast<size_t>(k) * n + i]];
    double mean, spread;
    const Row ys = standardised(yp, mean, spread);
    const Nipals m = nipals(xs, ys, a);
    Table crossed(n, a);
    for (const Fold& f : all) predictFold(f, yp, a, crossed);
    double fit = 0, cross = 0, total = 0;
    for (int i = 0; i < n; i++) {
      const double v = m.a ? dot(xs[i], m.coef[m.a - 1], xs.cols) * spread + mean : mean;
      fit += (yp[i] - v) * (yp[i] - v);
      cross += (yp[i] - crossed[i][a - 1]) * (yp[i] - crossed[i][a - 1]);
      total += (yp[i] - mean) * (yp[i] - mean);
    }
    r.r2[k] = 1 - fit / total;
    r.q2[k] = 1 - cross / total;
  });
  return r;
}

}
