#ifndef DISPLACEMENTCOLOUR__H
#define DISPLACEMENTCOLOUR__H

/** Pale yellow over orange to dark red for t from 0 to 1: how far an atom
    moved (Trajectory) or fluctuates (MD Analysis, RMSF). */
inline void displacementColour(double t, float rgb[3])
{
  static const float stop[3][3] = {{1.00f, 0.95f, 0.70f},
                                   {0.99f, 0.55f, 0.20f},
                                   {0.55f, 0.05f, 0.10f}};
  if (t < 0) t = 0;
  if (t > 1) t = 1;
  const int k = t < 0.5 ? 0 : 1;
  const float u = (float)(t < 0.5 ? t * 2 : t * 2 - 1);
  for (int i = 0; i < 3; i++)
    rgb[i] = stop[k][i] + u * (stop[k + 1][i] - stop[k][i]);
}

#endif
