---
type: map
title: "GPUs (#526): the queue's .Q keys, launch_gpus/launch_gputype, gensub -G/-g/-U, GROMACSGpu*"
area: codereg
paths: [include/tdat/Queue.H, src/tdat/resources/Queue.C, include/dsm/TaskJob.H, src/dsm/edsiimpl/TaskJob.C, src/comm/commxt/LaunchBatch.C, src/comm/commxt/Launch.C, include/tdat/GpuLaunchCheck.H, src/apps/launcher/LaunchPanel.C, src/apps/machregister/WxMachineRegister.C, scripts/processmachine, scripts/gensub, src/apps/launch/ecce-launch.C, tests/launch/gensub_gpu_test.py]
issues: [526]
---
- Per queue in `<m>.Q`: `maxGpus` (0/absent = no GPUs; the Launcher hides its
  field), `gpuTypes` (space separated), `gpuRequest` (`{type}`, `{n}`; empty =
  Slurm's `--gpus={type}:{n}`). processmachine owns the three keys like
  `requestLines`; `gpuRequest` is %-escaped on the wire.
- Per calculation: `launch_gpus`, `launch_gputype` (Launchdata.gpus/gpuType),
  so reruns keep them. `MachinePreferences` holds them per machine for the
  session only, like threads.
- `LaunchBatch::queueArgs` sets `##requestlines##` and the GPU keys for both
  the Launcher and Launch Selected/ecce-launch. Before #526 the Launcher's own
  buildArgs never passed the queue's request lines; it now does.
- `Launch::instanceScript` passes `-G n`, `-g type`, `-U form`. gensub adds
  the request line after the request lines unless the header already uses
  `$gpus` (also a placeholder, with `$gpuType`; with type Any `$gpuType:` is
  removed first, else the empty-value filter drops the whole line, #1464),
  and for GROMACS runs mdrun as one rank, one node, one GPU (`mpiRanks` 1,
  `threads` = procs, so `--ntasks=1 --cpus-per-task=N`; `mpirun --bind-to
  none`, or Open MPI pins the lone rank's threads to one core) with `-nb gpu`
  and `-pme`/`-bonded` `gpu` for integrator md, `auto` otherwise (GPU PME
  rejects steep); never `-update gpu` (pull code, all-bonds constraints). `GROMACSGpu`/`GROMACSGpuModules` in CONFIG replace
  the CPU program/modules only when GPUs are requested.
- `LaunchBatch::prepare` checks the effective GPU count (gpus= or stored)
  against the queue's `maxGpus` on every launch, not only with gpus=.
- Launch check (`GpuLaunchCheck::warning`, header-only): warns, never blocks,
  for GPUs on another code or a GROMACS program/modules with no
  cuda/gpu/sycl/hip/rocm/opencl in the name.
- Not covered: configuration profiles (JsonConfigurationProfile) and the
  server TUI do not carry the GPU keys.
