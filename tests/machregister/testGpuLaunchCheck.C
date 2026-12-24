//  Driver for include/tdat/GpuLaunchCheck.H (#526): GPUs for a non-GROMACS
//  code, or for a GROMACS that does not look like a GPU build, warn; a CUDA
//  program or module does not.  Header-only; run via run_tests.py.
#include <cstdio>
#include <map>
#include <string>
#include "../../include/tdat/GpuLaunchCheck.H"

static int failures = 0;

static void check(bool ok, const char* what, const std::string& got)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) { printf("      got: %s\n", got.c_str()); failures++; }
}

static bool has(const std::string& s, const char* t)
{ return s.find(t) != std::string::npos; }

int main()
{
    std::map<std::string, std::string> cfg;
    std::string w;
    cfg["gromacs"] = "/hpc2n/eb/software/GROMACS/2024.1-foss-2023b/bin/gmx";
    cfg["gromacsmodules"] = "GCC/13.2.0 OpenMPI/4.1.6 GROMACS/2024.1";

    w = GpuLaunchCheck::warning(cfg, "GROMACS", 0);
    check(w.empty(), "no GPUs: nothing", w);
    w = GpuLaunchCheck::warning(cfg, "GROMACS", 1);
    check(has(w, "1 GPU requested") && has(w, "GPU (CUDA) build") &&
          has(w, "GROMACS/2024.1"), "CPU GROMACS with a GPU warns", w);
    w = GpuLaunchCheck::warning(cfg, "ORCA", 2);
    check(has(w, "2 GPUs requested") && has(w, "ORCA on CPUs only"),
          "GPUs for ORCA warn", w);
    w = GpuLaunchCheck::warning(cfg, "LAMMPS", 2, true);
    check(w.empty(), "a code whose file has a GPU program: nothing", w);

    cfg["gromacsgpumodules"] = "GCC/13.2.0 OpenMPI/4.1.6 GROMACS/2024.3-CUDA-12.4.0";
    w = GpuLaunchCheck::warning(cfg, "GROMACS", 1);
    check(w.empty(), "GPU modules with CUDA: nothing", w);

    cfg.erase("gromacsgpumodules");
    cfg["gromacsgpu"] = "/sw/GROMACS/2024.3-foss-2023b-CUDA-12.4.0/bin/gmx";
    w = GpuLaunchCheck::warning(cfg, "GROMACS", 1);
    check(w.empty(), "GPU program with CUDA: nothing", w);

    //  #1464: one GPU per GROMACS job; more is said, not silently held.
    w = GpuLaunchCheck::warning(cfg, "GROMACS", 4);
    check(has(w, "4 GPUs requested") && has(w, "uses one GPU"),
          "4 GPUs for GROMACS warn that one is asked for", w);

    cfg["gromacsgpu"] = "-";
    w = GpuLaunchCheck::warning(cfg, "GROMACS", 1);
    check(!w.empty(), "a cleared GPU program falls back to the CPU one", w);

    printf("%s\n", failures ? "FAIL" : "PASS");
    return failures ? 1 : 0;
}
