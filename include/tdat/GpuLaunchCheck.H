#ifndef GPULAUNCHCHECK_H
#define GPULAUNCHCHECK_H

#include <cctype>
#include <map>
#include <string>

// GPUs asked for in the Launcher only help a GROMACS run whose mdrun is a GPU
// build; any other code would hold them idle, and a CPU-only mdrun stops at
// "-nb gpu".  Both are warnings (the build may be named oddly), never a
// refusal.  Header-only so a test can use it without the libraries.
namespace GpuLaunchCheck
{
    inline std::string lower(const std::string& s)
    {
        std::string r = s;
        for (size_t i = 0; i < r.size(); i++)
            r[i] = (char)std::tolower((unsigned char)r[i]);
        return r;
    }

    // What the job script will use: the GPU key when set, else the CPU one.
    inline std::string pick(const std::map<std::string, std::string>& cfg,
                            const std::string& gpuKey, const std::string& key)
    {
        std::map<std::string, std::string>::const_iterator it = cfg.find(gpuKey);
        if (it != cfg.end() && it->second.find_first_not_of(" \t\r\n") !=
                                   std::string::npos && it->second != "-")
            return it->second;
        it = cfg.find(key);
        return it == cfg.end() ? std::string() : it->second;
    }

    // A program path or module list that names a GPU build.
    inline bool looksGpu(const std::string& text)
    {
        static const char* const marks[] = { "cuda", "gpu", "sycl", "hip",
                                             "rocm", "opencl" };
        std::string t = lower(text);
        for (size_t i = 0; i < sizeof(marks) / sizeof(marks[0]); i++)
            if (t.find(marks[i]) != std::string::npos)
                return true;
        return false;
    }

    // cfg: the machine's effective CONFIG (RefMachine::config, lower-case
    // keys).  usesGpus: the code's own file has a GPU program row; its job
    // script then asks the program itself.  "" when there is nothing to warn about.
    inline std::string warning(const std::map<std::string, std::string>& cfg,
                               const std::string& code, unsigned long gpus,
                               bool usesGpus = false)
    {
        if (gpus == 0)
            return "";
        const std::string n = std::to_string(gpus) +
                              (gpus == 1 ? " GPU" : " GPUs");
        if (usesGpus && lower(code) != "gromacs")
            return "";
        if (lower(code) != "gromacs")
            return n + " requested, but ECCE runs " + code + " on CPUs only: "
                   "the job holds the GPUs without using them. Set GPUs to 0 "
                   "unless the machine's own command for " + code +
                   " uses them.";
        //  One mdrun rank drives one GPU; the job script asks for one.
        const std::string more = gpus > 1
            ? n + " requested, but a GROMACS run uses one GPU: the job asks "
                  "for 1. " : "";
        const std::string prog = pick(cfg, "gromacsgpu", "gromacs");
        const std::string mods = pick(cfg, "gromacsgpumodules", "gromacsmodules");
        if (looksGpu(prog) || looksGpu(mods))
            return more.empty() ? "" : more.substr(0, more.size() - 1);
        return more + n + " requested, but neither the GROMACS program (" +
               (prog.empty() ? std::string("none set") : prog) +
               ") nor its modules (" +
               (mods.empty() ? std::string("none") : mods) +
               ") look like a GPU (CUDA) build. A CPU-only mdrun stops at "
               "-nb gpu. Set the GPU program or GPU modules for GROMACS in "
               "Tools > Register Machines, Codes tab.";
    }
}

#endif
