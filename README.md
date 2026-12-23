# EPANET-MSX Wall Transport

CPU implementation of monotonic wall-state remapping and pipe-level OpenMP
parallelism for [USEPA EPANET-MSX](https://github.com/USEPA/EPANETMSX).
The solver updates wall-species values after water parcels move along a pipe.
The monotonic scan reuses the search position for the next parcel.

| Source | Paper version |
| --- | --- |
| Repository root | Stage 2, `D_p`: monotonic remapping with pipe-level OpenMP |
| [variants/stage1](variants/stage1) | Stage 1, `B`: serial monotonic remapping |
| [experiments/restart-omp](experiments/restart-omp) | Experimental `C_p`: restart search with the same pipe-level framework |
| [patches](patches) | Stage 1 and Stage 2 diffs against the project's instrumented baseline |

## Build and run on Windows

Run these commands from the repository root in an x64 Visual Studio Developer
PowerShell with CMake and the C++ build tools installed.

```powershell
cmake -S . -B build/stage2 -A x64
cmake --build build/stage2 --config Release
cmake --install build/stage2 --config Release --prefix build/install-stage2
```

Use the installed `bin/runepanetmsx.exe` and its accompanying DLLs. For Stage 1,
use `variants/stage1` as the source directory and a separate build directory.
Verify that CMake finds OpenMP for Stage 2. Set `MSX_WALL_SHIFT_THREADS` to
control the number of wall-remapping workers, with `OMP_NUM_THREADS` at least
as large. The default wall dispatcher chooses its chunk size from the number
of active pipes and workers.

Use a separate working directory for each case. If the MSX input selects the
Visual C compiler, copy [runvc.bat](src/run/runvc.bat) to that case directory.

## Source and related work

The upstream EPANET-MSX baseline is [85a303d](https://github.com/USEPA/EPANETMSX/commit/85a303dca05859389eced63fabd5ea145c096333).
The original license and notices are included in [license.txt](license.txt)
and the [bundled EPANET license](EPANET2.2/SRC_engines/LICENSE).
The Stage 1 and Stage 2 snapshots come from the study's v19 source archive.
The separately published [BIT-09 patch](https://github.com/epanet-js/epanet-msx-review/tree/main/1-bit-identical/BIT-09-segment-advection)
also reuses the search position for wall-state remapping.
