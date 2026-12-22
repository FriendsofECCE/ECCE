"""Which loops of kernels.hpp ecce-qm should pick on this machine."""
import platform, subprocess


def has_avx2():
    if platform.machine() not in ("x86_64", "AMD64"):
        return False
    if platform.system() == "Darwin":
        q = subprocess.run(["sysctl", "-n", "hw.optional.avx2_0", "hw.optional.fma"], capture_output=True, text=True)
        return q.stdout.split() == ["1", "1"]
    if platform.system() == "Windows":
        import ctypes
        return bool(ctypes.windll.kernel32.IsProcessorFeaturePresent(40))  # PF_AVX2_INSTRUCTIONS_AVAILABLE
    return {"avx2", "fma"} <= set(open("/proc/cpuinfo").read().split())


def expected():
    return "avx2" if has_avx2() else "base"
