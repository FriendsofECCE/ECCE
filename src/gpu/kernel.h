/* What a kernel source needs to be compiled twice: by clang to PTX for an
   NVIDIA card, and by the ordinary compiler, where loops over blocks and
   threads run the same code.  Plain C, no headers: there is no library on
   the card.

     GPU_KERNEL(name, Args) {              one block; Args a, int block, int threads
       GPU_SHARED float s[128];            memory of the block
       GPU_PRIVATE(float, acc, 4);         registers kept from one phase to the next
       GPU_THREADS(t) { ... }              a phase: all threads, then a barrier
     }

   A pointer to memory of the block is "GPU_LOCAL float*".
   Outside GPU_THREADS only what is the same for every thread may be computed. */
#ifndef ECCE_GPU_KERNEL_H
#define ECCE_GPU_KERNEL_H

#define GPU_MAX_THREADS 512

#ifdef __NVPTX__
#define GPU_KERNEL(name, Args) __attribute__((nvptx_kernel)) void name(Args a, int gpu_first) { \
  const int block = gpu_first + __nvvm_read_ptx_sreg_ctaid_x(), threads = __nvvm_read_ptx_sreg_ntid_x(); (void)threads; name##_body(a, block, threads); } \
  static inline __attribute__((always_inline)) void name##_body(Args a, int block, int threads)
#define GPU_DECLARE(name, Args) static inline __attribute__((always_inline)) void name##_body(Args a, int block, int threads);
#define GPU_SHARED static __attribute__((address_space(3), aligned(16)))
#define GPU_LOCAL __attribute__((address_space(3)))
#define GPU_PRIVATE(type, name, n) type name[n]
#define GPU_P(name, t) name
#define GPU_THREADS(t) for (int t = __nvvm_read_ptx_sreg_tid_x(), gpu_once = ((void)t, 1); gpu_once; gpu_once = 0, __syncthreads())
#define GPU_ATOMIC_ADD(p, v) ((void)__atomic_fetch_add((p), (v), __ATOMIC_RELAXED))
#define GPU_INLINE static inline __attribute__((always_inline))
#define GPU_UNROLL _Pragma("unroll")
#else
#ifdef __cplusplus
#error "kernel sources are C"
#endif
#define GPU_KERNEL(name, Args) void name(const void* gpu_args, int block, int threads) { name##_body(*(const Args*)gpu_args, block, threads); } \
  static void name##_body(Args a, int block, int threads)
#define GPU_DECLARE(name, Args) static void name##_body(Args a, int block, int threads); void name(const void*, int, int);
#define GPU_SHARED _Alignas(16)
#define GPU_LOCAL
#define GPU_PRIVATE(type, name, n) type name[GPU_MAX_THREADS][n]
#define GPU_P(name, t) name[t]
#define GPU_THREADS(t) for (int t = 0; t < threads; ++t)
#define GPU_ATOMIC_ADD(p, v) do { float* gpu_p = (p); const float gpu_v = (v); _Pragma("omp atomic") *gpu_p += gpu_v; } while (0)
#define GPU_INLINE static inline
#define GPU_UNROLL
#endif

/* e^x to about one unit in the last place; no library function on the card. */
GPU_INLINE float gpu_exp(float x) {
  union { int i; float f; } u;
  if (x < -87.f) return 0.f;
  if (x > 88.f) x = 88.f;
  const float z = x * 1.44269504f;
  const int n = (int)(z < 0 ? z - 0.5f : z + 0.5f);
  x -= (float)n * 0.693359375f;
  x += (float)n * 2.12194440e-4f;
  const float p = ((((1.9875691500e-4f * x + 1.3981999507e-3f) * x + 8.3334519073e-3f) * x + 4.1665795894e-2f) * x + 1.6666665459e-1f) * x + 5.0000001201e-1f;
  u.i = (n + 127) << 23;
  return (p * x * x + x + 1.f) * u.f;
}
#endif
