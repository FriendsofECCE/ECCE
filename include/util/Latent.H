#ifndef LATENT_H
#define LATENT_H

#include <cstddef>
#include <vector>

//  Latent-variable models of a table (rows: molecules, columns: descriptors):
//  principal components (PCA) and partial least squares with one response (PLS).
namespace Latent {

typedef std::vector<double> Row;

//  Row by row.
struct Table {
  int rows, cols;
  Row v;
  Table() : rows(0), cols(0) {}
  Table(int r, int c) : rows(r), cols(c), v(static_cast<size_t>(r) * c, 0.0) {}
  double*       operator[](int i) { return &v[static_cast<size_t>(i) * cols]; }
  const double* operator[](int i) const { return &v[static_cast<size_t>(i) * cols]; }
};

//  UV: unit variance; PARETO: divided by the root of the standard deviation;
//  CENTRE: the mean only; NONE: as it is.
enum Scaling { UV, PARETO, CENTRE, NONE };

struct Scaled {
  Table x;
  Row   mean, scale;
};
Scaled scaled(const Table& x, Scaling s);

struct Components {
  Scaled data;
  Table  scores, loadings;      // N x A, K x A; the largest loading of a component is positive
  Row    squares;               // of each component
  double total;                 // sum of squares of the scaled table
  Table  rest;                  // A x N: a row's squares left over after 1..A components
  Row    press;                 // 0..A components; empty without cross-validation
};

//  At most `most` components, never more than the table has directions.
//  groups < 2: no cross-validation.
Components pca(const Table& x, Scaling s, int most, int groups);

struct Projection {
  Scaled data;
  double yMean, yScale;
  Table  weights, scores, loadings;   // K x A, N x A, K x A
  Table  star;                        // K x A: scores = scaled x * star
  Table  coef;                        // A x K: scaled coefficients of 1..A components
  Row    yLoadings;
  Table  rest;                        // A x N, as for PCA
  Table  crossed;                     // N x A: predictions of rows left out; empty without
};

//  NIPALS; row i is left out with the group i mod `groups`.
Projection pls(const Table& x, const Row& y, Scaling s, int most, int groups);

//  R2 and Q2 of models with a components for the responses y[order]; `orders`
//  has rows(x) places per model.
struct Chance {
  Row r2, q2;
};
Chance permuted(const Table& x, const Row& y, Scaling s, int a, int groups, const std::vector<int>& orders);

}

#endif
