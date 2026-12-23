# Restart-OMP ablation

This patch supplies the optional restart-search version used in the study's
algorithm-versus-parallelism comparison. It comes from the project's
`codex/ems-revision-execution` branch, commit
`d4ad6a92a7a89ca0898b052de15fe9f5515e8f70`
(`feat(e1): add restart omp ablation benchmark`, 2026-09-28).
The patch contains the change to `src/solver/msxqual.c` from that commit,
with paths adjusted to match the public repository.

Apply it in a separate checkout before building the experimental solver:

```powershell
git apply --check experiments/restart-omp/restart-omp.patch
git apply experiments/restart-omp/restart-omp.patch
cmake -S . -B build/restart-omp -A x64
cmake --build build/restart-omp --config Release
```

Set `MSX_WALL_SHIFT_ALGORITHM=restart` for `C_p`. Clear the variable for the
monotonic kernel and use the same `MSX_WALL_SHIFT_THREADS` and
`OMP_NUM_THREADS` for a paired comparison. The patched dispatch accepts
`MSX_WALL_SHIFT_CHUNK_MODE=static`, `dynamic1`, or `fixed64`.
Leave that variable unset for adaptive dispatch.
