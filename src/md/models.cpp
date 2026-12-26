#include "models.hpp"

namespace md {

// Epsilon and force constants are converted from the K or kcal/mol of the
// papers; sigma of the ions from Rmin/2.
const std::vector<Model>& models() {
  static const std::vector<Model> all = {
      {"noble-gases",
       "Rutkai, Thol, Span, Vrabec, Mol. Phys. 115, 1104 (2017), full Lennard-Jones: use lj_cutoff tail",
       R"(types
Ne 20.1797 0 0.28010 0.282035
Ar 39.948 0 0.33952 0.971046
Kr 83.798 0 0.36274 1.351765
Xe 131.293 0 0.39490 1.880233
end
)"},
      {"spce",
       "rigid; Berendsen, Grigera, Straatsma, J. Phys. Chem. 91, 6269 (1987)",
       R"(types
OW 15.9994 -0.8476 0.316557 0.650194
HW 1.008 0.4238 0 0
end
molecule water
  atom OW 0 0 0
  atom HW 0.0816490 0 0.0577359
  atom HW -0.0816490 0 0.0577359
  bond 1 2 0.1 rigid
  bond 1 3 0.1 rigid
  angle 2 1 3 109.47 rigid
end
)"},
      {"tip3p",
       "rigid; Jorgensen, Chandrasekhar, Madura, Impey, Klein, J. Chem. Phys. 79, 926 (1983)",
       R"(types
OW 15.9994 -0.834 0.315061 0.636386
HW 1.008 0.417 0 0
end
molecule water
  atom OW 0 0 0
  atom HW 0.0756950 0 0.0585882
  atom HW -0.0756950 0 0.0585882
  bond 1 2 0.09572 rigid
  bond 1 3 0.09572 rigid
  angle 2 1 3 104.52 rigid
end
)"},
      {"spcfw",
       "flexible, time step at most 0.001; Wu, Tepper, Voth, J. Chem. Phys. 124, 024503 (2006)",
       R"(types
OW 15.9994 -0.82 0.3165492 0.650299
HW 1.008 0.41 0 0
end
molecule water
  atom OW 0 0 0
  atom HW 0.0845060 0 0.0556792
  atom HW -0.0845060 0 0.0556792
  bond 1 2 0.1012 443153.4
  bond 1 3 0.1012 443153.4
  angle 2 1 3 113.24 317.5656
end
)"},
      {"nacl-spce",
       "ions for SPC/E; Joung, Cheatham, J. Phys. Chem. B 112, 9020 (2008)",
       R"(types
Na 22.98977 1 0.215954 1.4754533
Cl 35.453 -1 0.483045 0.0534924
end
)"},
      {"nacl-tip3p",
       "ions for TIP3P; Joung, Cheatham, J. Phys. Chem. B 112, 9020 (2008)",
       R"(types
Na 22.98977 1 0.243928 0.3658460
Cl 35.453 -1 0.447766 0.1489127
end
)"},
      {"trappe",
       "TraPPE-UA, CHn as one site: Martin, Siepmann, J. Phys. Chem. B 102, 2569 (1998); methanol: Chen, Potoff, Siepmann, J. Phys. Chem. B 105, 3093 (2001); use lj_cutoff tail",
       R"(types
CH4 16.043 0 0.37300 1.230540
CH3 15.035 0 0.37500 0.814817
CH2 14.027 0 0.39500 0.382465
CM 15.035 0.265 0.37500 0.814817
OM 15.9994 -0.7 0.30200 0.773245
HM 1.008 0.435 0 0
end
molecule ethane
  atom CH3 0 0 0
  atom CH3 0.154 0 0
  bond 1 2 0.154 rigid
end
molecule propane
  atom CH3 0.154 0 0
  atom CH2 0 0 0
  atom CH3 -0.0626374 0.1406860 0
  bond 1 2 0.154 rigid
  bond 2 3 0.154 rigid
  angle 1 2 3 114 519.6539
end
molecule methanol
  atom CM 0.143 0 0
  atom OM 0 0 0
  atom HM -0.0299853 0.0896166 0
  bond 1 2 0.143 rigid
  bond 2 3 0.0945 rigid
  angle 1 2 3 108.5 460.6212
end
)"},
      {"kremer-grest",
       "bead-spring polymer, reduced units; Kremer and Grest, J. Chem. Phys. 92, 5057 (1990)",
       R"(units lj
lj_cutoff wca
types
bead 1 0 1 1
end
)"},
      {"cooke-lipid",
       "lipid of one head and two tail beads that forms bilayers without water, reduced units; Cooke, Kremer and Deserno, Phys. Rev. E 72, 011506 (2005)",
       R"(units lj
lj_cutoff wca
timestep 0.01
thermostat_tau 1
types
head 1 0 0.95 1
tail 1 0 1 1
end
pairs
head tail 0.95 1
end
attraction tail tail 1 1.6
molecule lipid
  atom head 0 0 0
  atom tail 0.95 0 0
  atom tail 1.95 0 0
  fene 1 2 30 1.5
  fene 2 3 30 1.5
  spring 1 3 4 10
end
)"},
  };
  return all;
}

}  // namespace md
