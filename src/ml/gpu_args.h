/* What the kernels of gpu_kernels.c get: one struct for all of them. */
#ifndef ECCE_ML_GPU_ARGS_H
#define ECCE_ML_GPU_ARGS_H
typedef struct { int m1, m2, m3; float c; } MlTerm;
/* g: first coupling number of the path, (2 l3 + 1) x (2 l1 + 1) of them per edge. */
typedef struct { int l1, l2, l3, weight, column, nTerms, firstTerm, g; } MlPath;
typedef struct { int a, b, c, first, n, firstLm; } MlMono;
typedef struct {
  int C, K, nlm, nIn, nOut, nPaths, nMonos, nTiles, nEdges, nG, columns, back;
  float gain;
  const MlPath* path; const MlTerm* term; const MlMono* mono; const int* lm;
  const int *species, *from, *firstEdge;           /* of atom, edge, atom */
  const int *tileEdge, *tileCount, *tileAtom;      /* up to 8 edges of one atom */
  const int *groupEdge, *firstGroup, *groupSpecies; /* edges of one atom from one species */
  const float *cut, *dCut, *norm;                  /* cut null: already in the basis */
  const float *W, *coef;                           /* coef: a set per species, "entries" columns */
  int entries;
  const float *Y, *x, *message, *dB, *fixed;       /* fixed: features of a species */
  float *H, *dH, *G, *dG, *S, *V, *A, *dA, *B, *dMsg, *dSent, *radial, *dY, *dDens;
} MlArgs;
#define ML_TILES 8     /* tiles of 8 edges in a block */
#define ML_MAX_C 128
#endif
