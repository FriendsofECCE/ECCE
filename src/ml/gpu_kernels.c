/* The kernels of the MACE evaluator for a graphics card (docs/ml/gpu.md).
   Channels run fastest in every array.  Shared arrays are sized for 128
   channels, 16 (l, m) and 64 hidden functions; gpu_evaluator.cpp checks that. */
#include "gemm_kernel.h"
#include "gpu_args.h"

/* y, dy -> activation and its derivative; back = 1: the last layer, times the cutoff. */
GPU_DECLARE(ml_activate, MlArgs)
GPU_KERNEL(ml_activate, MlArgs) {
  GPU_THREADS(t) {
    const int e = block * (threads / a.K) + t / a.K, i = t % a.K;
    if (e < a.nEdges) {
      float *h = a.H + (long long)e * a.K + i, *d = a.dH + (long long)e * a.K + i;
      const float y = *h, dy = *d, g = 1.f / (1.f + gpu_exp(-y));
      float x = a.gain * y * g, dx = a.gain * dy * g * (1.f + y * (1.f - g));
      if (a.back && a.cut) { dx = dx * a.cut[e] + x * a.dCut[e]; x *= a.cut[e]; }
      *h = x; *d = dx;
    }
  }
}

/* Coupling numbers of an edge, or (back) from dE/d(them) to dE/dY.  They are
   stored edge by edge for each number, so that the threads read side by side. */
GPU_DECLARE(ml_couple, MlArgs)
GPU_KERNEL(ml_couple, MlArgs) {
  GPU_SHARED float y[16 * 64];
  const long long first = (long long)block * 64;
  GPU_THREADS(t) for (int i = t; i < a.nlm * 64; i += threads) y[i] = !a.back && first + i / a.nlm < a.nEdges ? a.Y[first * a.nlm + i] : 0.f;
  GPU_THREADS(t) if (first + t < a.nEdges) {
    for (int k = 0; k < a.nPaths; ++k) {
      const MlPath p = a.path[k];
      if (!a.back) for (int i = 0; i < (2 * p.l1 + 1) * (2 * p.l3 + 1); ++i) a.G[(long long)(p.g + i) * a.nEdges + first + t] = 0;
      for (int i = 0; i < p.nTerms; ++i) {
        const MlTerm q = a.term[p.firstTerm + i];
        const long long at = (long long)(p.g + q.m3 * (2 * p.l1 + 1) + q.m1) * a.nEdges + first + t;
        const int lm = t * a.nlm + p.l2 * p.l2 + q.m2;
        if (a.back) y[lm] += q.c * a.dG[at]; else a.G[at] += q.c * y[lm];
      }
    }
  }
  GPU_THREADS(t) if (a.back) for (int i = t; i < a.nlm * 64; i += threads) if (first + i / a.nlm < a.nEdges) a.dY[first * a.nlm + i] += y[i];
}

/* First layer: hidden functions x harmonics, summed over a group. */
GPU_DECLARE(ml_sums, MlArgs)
GPU_KERNEL(ml_sums, MlArgs) {
  GPU_THREADS(t) {
    const int k = t % a.K, half = t / a.K * 8;
    float s[8];
    GPU_UNROLL for (int i = 0; i < 8; ++i) s[i] = 0;
    for (int e = a.groupEdge[block]; e < a.groupEdge[block + 1]; ++e) {
      const float h = a.H[(long long)e * a.K + k];
      const float* y = a.Y + (long long)e * a.nlm + half;
      GPU_UNROLL for (int i = 0; i < 8; ++i) if (half + i < a.nlm) s[i] += h * y[i];
    }
    GPU_UNROLL for (int i = 0; i < 8; ++i) if (half + i < a.nlm) a.S[((long long)block * a.nlm + half + i) * a.K + k] = s[i];
  }
}

/* First layer: V, the weights times these sums, times the features of the
   species, summed over the groups of an atom; back: dE/dV from dE/dA. */
GPU_DECLARE(ml_spread, MlArgs)
GPU_KERNEL(ml_spread, MlArgs) {
  GPU_THREADS(c) for (int g = a.firstGroup[block]; g < a.firstGroup[block + 1]; ++g) {
    const float f = a.fixed[a.groupSpecies[g] * a.C + c];
    float *A = (a.back ? a.dA : a.A) + (long long)block * a.columns * a.C + c, *v = a.V + (long long)g * a.columns * a.C + c;
    for (int k = 0; k < a.nPaths; ++k) {
      const MlPath p = a.path[k];
      for (int i = 0; i < p.nTerms; ++i) {
        const MlTerm q = a.term[p.firstTerm + i];
        const int to = (p.column + q.m3) * a.C, at = (p.column + q.m2) * a.C;
        if (a.back) v[at] += q.c * f * A[to]; else A[to] += q.c * f * v[at];
      }
    }
  }
}

/* First layer back: a block is one edge of the group list, a thread one hidden function. */
GPU_DECLARE(ml_sums_back, MlArgs)
GPU_KERNEL(ml_sums_back, MlArgs) {
  GPU_SHARED float s[17 * 64];
  const float* Q = a.S + (long long)a.tileAtom[block] * a.nlm * a.K;
  GPU_THREADS(k) if (k < a.K) {   /* a block has at least 17 threads */
    const float h = a.H[(long long)block * a.K + k], d = a.dH[(long long)block * a.K + k];
    float r = 0;
    for (int i = 0; i < a.nlm; ++i) { const float q = Q[i * a.K + k]; s[i * 64 + k] = q * h; r += a.Y[(long long)block * a.nlm + i] * q; }
    s[16 * 64 + k] = r * d;
  }
  GPU_THREADS(t) if (t < a.nlm || t == 16) {
    float v = 0;
    for (int k = 0; k < a.K; ++k) v += s[t * 64 + k];
    if (t == 16) a.radial[block] += v; else a.dY[(long long)block * a.nlm + t] += v;
  }
}

/* The other layers.  A block has 8 tiles of 8 edges, a thread 8 channels of
   one tile.  The radial weights of a path are made in registers and used at
   once: written out they would be 5 kB per edge. */
GPU_INLINE void ml_weights_fill(const MlArgs* a, const MlPath* p, int p0, int block, int t, GPU_LOCAL float* w, GPU_LOCAL float* h, const float* H) {
  const float* v = t % 128 < a->C ? a->W + (p->weight * a->C + t % 128) + (long long)p0 * a->nPaths * a->C : 0;
  const int threads = a->C / 8 * ML_TILES;
  if (w) for (int c = t; c < a->C; c += threads) for (int q = 0; q < GEMM_DEPTH; q += 8) {
    const float* u = v + (c - t);
    float got[8];
    GPU_UNROLL for (int i = 0; i < 8; ++i) got[i] = p0 + q + i < a->K ? u[(long long)(q + i) * a->nPaths * a->C] : 0.f;
    GPU_UNROLL for (int i = 0; i < 8; ++i) w[(q + i) * ML_MAX_C + c] = got[i];
  }
  /* With less than 64 channels there are fewer threads than edges. */
  for (int j = t; j < 64; j += threads) {
    const int tile = block * ML_TILES + j / 8, e = tile < a->nTiles && j % 8 < a->tileCount[tile] ? a->tileEdge[tile] + j % 8 : -1;
    const float* x = e < 0 ? 0 : H + (long long)e * a->K + p0;
    for (int q = 0; q < GEMM_DEPTH; q += 8) {
      float got[8];
      GPU_UNROLL for (int i = 0; i < 8; ++i) got[i] = x && p0 + q + i < a->K ? x[q + i] : 0.f;
      GPU_UNROLL for (int i = 0; i < 8; ++i) h[(q + i) * 64 + j] = got[i];
    }
  }
}

GPU_DECLARE(ml_gather, MlArgs)
GPU_KERNEL(ml_gather, MlArgs) {
  GPU_SHARED float w[GEMM_DEPTH * ML_MAX_C];
  GPU_SHARED float h[GEMM_DEPTH * 64];
  GPU_PRIVATE(float, r, 64);
  GPU_PRIVATE(float, sum, 56);
  const int wide = a.C / 8;
  for (int k = 0; k < a.nPaths; ++k) {
    const MlPath p = a.path[k];
    const int n1 = 2 * p.l1 + 1, n3 = 2 * p.l3 + 1;
    GPU_THREADS(t) { GPU_UNROLL for (int i = 0; i < 64; ++i) GPU_P(r, t)[i] = 0; }
    for (int p0 = 0; p0 < a.K; p0 += GEMM_DEPTH) {
      GPU_THREADS(t) ml_weights_fill(&a, &p, p0, block, t, w, h, a.H);
      GPU_THREADS(t) gemm_tile(w + t % wide * 8, ML_MAX_C, h + t / wide * 8, 64, GPU_P(r, t));
    }
    GPU_THREADS(t) {
      GPU_UNROLL for (int i = 0; i < 56; ++i) GPU_P(sum, t)[i] = 0;
      const int tile = block * ML_TILES + t / wide, count = tile < a.nTiles ? a.tileCount[tile] : 0;
      GPU_UNROLL for (int j = 0; j < 8; ++j) if (j < count) {
        const int e = a.tileEdge[tile] + j;
        const float* g = a.G + (long long)p.g * a.nEdges + e;
        for (int m1 = 0; m1 < n1; ++m1) {
          const float* f = (const float*)__builtin_assume_aligned(a.x + ((long long)a.from[e] * a.nIn + p.l1 * p.l1 + m1) * a.C + t % wide * 8, 16);
          float v[8];
          GPU_UNROLL for (int c = 0; c < 8; ++c) v[c] = f[c] * GPU_P(r, t)[j * 8 + c];
          GPU_UNROLL for (int m3 = 0; m3 < 7; ++m3) if (m3 < n3) {
            const float q = g[(long long)(m3 * n1 + m1) * a.nEdges];
            GPU_UNROLL for (int c = 0; c < 8; ++c) GPU_P(sum, t)[m3 * 8 + c] += q * v[c];
          }
        }
      }
    }
    /* Several tiles, in other blocks too, may belong to one atom. */
    GPU_THREADS(t) if (block * ML_TILES + t / wide < a.nTiles)
      GPU_UNROLL for (int m3 = 0; m3 < 7; ++m3) if (m3 < n3) GPU_UNROLL for (int c = 0; c < 8; ++c)
        GPU_ATOMIC_ADD(a.A + ((long long)a.tileAtom[block * ML_TILES + t / wide] * a.columns + p.column + m3) * a.C + t % wide * 8 + c, GPU_P(sum, t)[m3 * 8 + c]);
  }
}

/* Back: with the weights r and their derivative s along the distance, the
   numbers dE/d(distance), dE/d(coupling) and the senders' share. */
GPU_DECLARE(ml_gather_back, MlArgs)
GPU_KERNEL(ml_gather_back, MlArgs) {
  /* The weights are not needed any more when the partial sums come. */
  GPU_SHARED float part[7 * ML_MAX_C / 8 * 64];
  GPU_LOCAL float *w = part, *h = w + GEMM_DEPTH * ML_MAX_C, *d = h + GEMM_DEPTH * 64;
  GPU_PRIVATE(float, r, 64);
  GPU_PRIVATE(float, s, 64);
  GPU_PRIVATE(float, along, 8);
  const int wide = a.C / 8;
  GPU_THREADS(t) { GPU_UNROLL for (int i = 0; i < 8; ++i) GPU_P(along, t)[i] = 0; }
  for (int k = 0; k <= a.nPaths; ++k) {
    if (k < a.nPaths) {
      const MlPath p = a.path[k];
      const int n1 = 2 * p.l1 + 1, n3 = 2 * p.l3 + 1;
      GPU_THREADS(t) { GPU_UNROLL for (int i = 0; i < 64; ++i) GPU_P(r, t)[i] = GPU_P(s, t)[i] = 0; }
      for (int p0 = 0; p0 < a.K; p0 += GEMM_DEPTH) {
        GPU_THREADS(t) { ml_weights_fill(&a, &p, p0, block, t, w, h, a.H); ml_weights_fill(&a, &p, p0, block, t, 0, d, a.dH); }
        GPU_THREADS(t) {
          gemm_tile(w + t % wide * 8, ML_MAX_C, h + t / wide * 8, 64, GPU_P(r, t));
          gemm_tile(w + t % wide * 8, ML_MAX_C, d + t / wide * 8, 64, GPU_P(s, t));
        }
      }
      for (int m1 = 0; m1 < n1; ++m1) {
        /* u = sum over m3 of coupling x dE/dA; also along the distance and to the sender. */
        GPU_THREADS(t) {
          const int tile = block * ML_TILES + t / wide, count = tile < a.nTiles ? a.tileCount[tile] : 0;
          if (count) {
            const float* A = (const float*)__builtin_assume_aligned(a.dA + ((long long)a.tileAtom[tile] * a.columns + p.column) * a.C + t % wide * 8, 16);
            float b[56];
            GPU_UNROLL for (int m3 = 0; m3 < 7; ++m3) GPU_UNROLL for (int c = 0; c < 8; ++c) b[m3 * 8 + c] = m3 < n3 ? A[m3 * a.C + c] : 0.f;
            GPU_UNROLL for (int j = 0; j < 8; ++j) if (j < count) {
              const int e = a.tileEdge[tile] + j;
              const long long at = ((long long)a.from[e] * a.nIn + p.l1 * p.l1 + m1) * a.C + t % wide * 8;
              const float *f = (const float*)__builtin_assume_aligned(a.x + at, 16), *g = a.G + (long long)(p.g + m1) * a.nEdges + e;
              float u[8];
              GPU_UNROLL for (int c = 0; c < 8; ++c) u[c] = 0;
              GPU_UNROLL for (int m3 = 0; m3 < 7; ++m3) if (m3 < n3) { const float q = g[(long long)(m3 * n1) * a.nEdges]; GPU_UNROLL for (int c = 0; c < 8; ++c) u[c] += q * b[m3 * 8 + c]; }
              float fr[8];
              GPU_UNROLL for (int c = 0; c < 8; ++c) fr[c] = f[c] * GPU_P(r, t)[j * 8 + c];
              GPU_UNROLL for (int m3 = 0; m3 < 7; ++m3) if (m3 < n3) {
                float v = 0;
                GPU_UNROLL for (int c = 0; c < 8; ++c) v += b[m3 * 8 + c] * fr[c];
                part[(m3 * ML_MAX_C / 8 + t % wide) * 64 + t / wide * 8 + j] = v;
              }
              GPU_UNROLL for (int c = 0; c < 8; ++c) {
                const float v = f[c];
                GPU_P(along, t)[j] += u[c] * v * GPU_P(s, t)[j * 8 + c];
                GPU_ATOMIC_ADD(a.dSent + at + c, u[c] * GPU_P(r, t)[j * 8 + c]);
              }
            }
          }
        }
        GPU_THREADS(t) for (int i = t; i < n3 * 64; i += threads) {
          const int m3 = i / 64, tile = block * ML_TILES + i % 64 / 8;
          if (tile < a.nTiles && i % 8 < a.tileCount[tile]) {
            float v = 0;
            GPU_UNROLL for (int q = 0; q < ML_MAX_C / 8; ++q) if (q < wide) v += part[(m3 * ML_MAX_C / 8 + q) * 64 + i % 64];
            a.dG[(long long)(p.g + m3 * n1 + m1) * a.nEdges + a.tileEdge[tile] + i % 8] = v;
          }
        }
      }
    } else {
      GPU_THREADS(t) { GPU_UNROLL for (int j = 0; j < 8; ++j) part[t % wide * 64 + t / wide * 8 + j] = GPU_P(along, t)[j]; }
      GPU_THREADS(t) for (int j = t; j < 64; j += threads) {
        const int tile = block * ML_TILES + j / 8;
        if (tile < a.nTiles && j % 8 < a.tileCount[tile]) {
          float v = 0;
          for (int i = 0; i < wide; ++i) v += part[i * 64 + j];
          a.radial[a.tileEdge[tile] + j % 8] += v;
        }
      }
    }
  }
}

/* Products of up to three message components; a block is an atom, a thread a channel. */
GPU_DECLARE(ml_contract, MlArgs)
GPU_KERNEL(ml_contract, MlArgs) {
  GPU_SHARED float x[16 * ML_MAX_C];
  GPU_SHARED float y[16 * ML_MAX_C];
  GPU_THREADS(c) {
    const float *m = a.message + (long long)block * a.nlm * a.C + c, *coef = a.coef + (long long)a.species[block] * a.entries * a.C + c;
    const float* b = a.dB + (long long)block * a.nOut * a.C + c;
    const int n = a.back ? a.nlm : a.nOut;
    for (int i = 0; i < a.nlm; ++i) x[i * ML_MAX_C + c] = m[i * a.C];
    for (int i = 0; i < n; ++i) y[i * ML_MAX_C + c] = 0;
    for (int i = 0; i < a.nMonos; ++i) {
      const MlMono q = a.mono[i];
      const float xa = x[q.a * ML_MAX_C + c], xb = q.b < 0 ? 1.f : x[q.b * ML_MAX_C + c], xc = q.c < 0 ? 1.f : x[q.c * ML_MAX_C + c];
      float v = 0;
      for (int k = 0; k < q.n; ++k) {
        const float w = coef[(long long)(q.first + k) * a.C];
        const int lm = a.lm[q.firstLm + k];
        if (a.back) v += w * b[lm * a.C]; else y[lm * ML_MAX_C + c] += w * xa * xb * xc;
      }
      if (a.back) {
        y[q.a * ML_MAX_C + c] += v * xb * xc;
        if (q.b >= 0) y[q.b * ML_MAX_C + c] += v * xa * xc;
        if (q.c >= 0) y[q.c * ML_MAX_C + c] += v * xa * xb;
      }
    }
    float* to = (a.back ? a.dMsg : a.B) + (long long)block * n * a.C + c;
    for (int i = 0; i < n; ++i) to[i * a.C] = y[i * ML_MAX_C + c];
  }
}

/* The message (back: its gradient) times 1 / (1 + density); back also the
   derivative with respect to the density. */
GPU_DECLARE(ml_scale, MlArgs)
GPU_KERNEL(ml_scale, MlArgs) {
  GPU_SHARED float s[ML_MAX_C];
  const float q = a.norm[block];
  GPU_THREADS(c) {
    float v = 0;
    for (int i = 0; i < a.nlm; ++i) {
      const long long at = ((long long)block * a.nlm + i) * a.C + c;
      if (a.back) v += a.dMsg[at] * a.message[at];
      a.dMsg[at] *= q;
    }
    s[c] = v;
  }
  GPU_THREADS(c) if (c == 0 && a.back) { float v = 0; for (int i = 0; i < a.C; ++i) v += s[i]; a.dDens[block] = -q * v; }
}
