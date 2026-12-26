// The few functions of the CUDA driver API that are used, declared from its
// documentation (docs.nvidia.com/cuda/cuda-driver-api).  The names with _v2
// are the 64-bit forms that the library exports.
#pragma once
#include <cstddef>

namespace eccegpu {
#ifdef _WIN32
#define ECCE_CUDA_CALL __stdcall
#else
#define ECCE_CUDA_CALL
#endif
using CUresult = int;  // 0: success
using CUdevice = int;
using CUcontext = struct CUctx_st*;
using CUmodule = struct CUmod_st*;
using CUfunction = struct CUfunc_st*;
using CUstream = struct CUstream_st*;
using CUdeviceptr = unsigned long long;
constexpr unsigned kBlockingSync = 0x04;           // CU_CTX_SCHED_BLOCKING_SYNC
constexpr int kJitErrorLog = 5, kJitErrorLogSize = 6;  // CU_JIT_ERROR_LOG_BUFFER(_SIZE_BYTES)

#define ECCE_CUDA_FUNCTIONS(X) \
  X(Init, "cuInit", (unsigned)) \
  X(DeviceGetCount, "cuDeviceGetCount", (int*)) \
  X(DeviceGet, "cuDeviceGet", (CUdevice*, int)) \
  X(DeviceGetName, "cuDeviceGetName", (char*, int, CUdevice)) \
  X(DeviceTotalMem, "cuDeviceTotalMem_v2", (size_t*, CUdevice)) \
  X(CtxCreate, "cuCtxCreate_v2", (CUcontext*, unsigned, CUdevice)) \
  X(CtxDestroy, "cuCtxDestroy_v2", (CUcontext)) \
  X(CtxSetCurrent, "cuCtxSetCurrent", (CUcontext)) \
  X(CtxSynchronize, "cuCtxSynchronize", ()) \
  X(ModuleLoadDataEx, "cuModuleLoadDataEx", (CUmodule*, const void*, unsigned, int*, void**)) \
  X(ModuleGetFunction, "cuModuleGetFunction", (CUfunction*, CUmodule, const char*)) \
  X(MemAlloc, "cuMemAlloc_v2", (CUdeviceptr*, size_t)) \
  X(MemFree, "cuMemFree_v2", (CUdeviceptr)) \
  X(MemGetInfo, "cuMemGetInfo_v2", (size_t*, size_t*)) \
  X(MemcpyHtoD, "cuMemcpyHtoD_v2", (CUdeviceptr, const void*, size_t)) \
  X(MemcpyDtoH, "cuMemcpyDtoH_v2", (void*, CUdeviceptr, size_t)) \
  X(MemAllocHost, "cuMemAllocHost_v2", (void**, size_t)) \
  X(MemFreeHost, "cuMemFreeHost", (void*)) \
  X(MemcpyHtoDAsync, "cuMemcpyHtoDAsync_v2", (CUdeviceptr, const void*, size_t, CUstream)) \
  X(MemsetD32, "cuMemsetD32_v2", (CUdeviceptr, unsigned, size_t)) \
  X(GetErrorString, "cuGetErrorString", (CUresult, const char**)) \
  X(LaunchKernel, "cuLaunchKernel", (CUfunction, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, CUstream, void**, void**))

struct Driver {
#define X(name, symbol, args) CUresult(ECCE_CUDA_CALL* name) args = nullptr;
  ECCE_CUDA_FUNCTIONS(X)
#undef X
};
}  // namespace eccegpu
