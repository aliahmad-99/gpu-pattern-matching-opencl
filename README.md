# OpenCL SAD Pattern Matcher

GPU-accelerated **sliding-window Sum of Absolute Differences (SAD)** subsequence
matching in OpenCL. A fixed-length query (M = 1000, two streams α/β) is slid over a
history of N elements; for every window the SAD distance is accumulated and the
global minimum is returned. A single-core CPU implementation provides the reference
answer, and a ladder of GPU kernels explores successive optimisations.

This was a GPU Computing course project; benchmarking was carried out on an
NVIDIA A100 (PCIe, 40 GB).

---

## What it does

For each valid offset `i` in `[0, N - M]`:

```
d(i) = Σ_{j=0}^{M-1} |hA[i+j] - qA[j]| + |hB[i+j] - qB[j]|
```

The result is `min_i d(i)`. Data is generated with a fixed seed, so runs are
reproducible and the GPU result can be checked against the CPU reference bit-for-bit
(integer-valued floats are used to avoid CPU/GPU rounding mismatches).

Each executable times its kernel(s), reports GFLOP/s and GB/s, verifies against the
CPU reference, and writes a `*_results.csv` next to the binary.

### Kernel variants

| Kernel | Idea |
|---|---|
| `pmNaive` | one work-item per offset, baseline |
| `pmNaiveUnroll` | inner-loop unrolling |
| `pmConstant` | query held in `__constant` memory |
| `pmLocal` | history tiled into `__local` (shared) memory |
| `pmMultiElem` / `pmMultiElemStrided` | multiple offsets per work-item; contiguous (uncoalesced) vs strided (coalesced) |
| `pmVec2` | `float2` vectorisation (α/β packed) |
| `pmMemoryOnly` / `pmComputeOnly` | roofline probes — isolate memory vs compute bound |
| `pmAtomicNoExit` / `pmEarlyExit` | global-min via atomics, with and without early termination |
| `reduceMin` | parallel reduction over per-group partial minima |

---

## Repository layout

```
.
├── include/
│   └── JC/                     # OpenCL host helpers (util, openCLHost, openCLUtil, matrix, data)
├── OpenCL SDK/                 # bundled headers + import libs (Windows)
│   ├── include/CL/
│   └── lib/{x64,x86}/OpenCL.lib
├── src/
│   ├── CMakeLists.txt          # top-level CMake entry (project lives here)
│   ├── common/common.hpp       # shared host code: data gen, Build, timing, verification
│   ├── patternKernels.ocl      # all OpenCL kernels (loaded at runtime)
│   ├── deviceQuery/            # lists platforms/devices
│   ├── naive/  constant/  local/  multiElem/  vec2/
│   ├── probes/                 # memory-only / compute-only roofline probes
│   ├── earlyExit/              # atomic + early-exit experiment
│   └── all/                    # runs every variant in one pass (target: patternAll)
└── bin/                        # build output (created by CMake)
```

> The kernel file `patternKernels.ocl` is read at runtime, so CMake copies it next to
> every executable automatically — don't move the binaries away from it.

---

## Prerequisites

- **CMake** ≥ 3.10
- A **C++ compiler** (MSVC on Windows, GCC/Clang on Linux)
- An **OpenCL runtime** for your GPU, plus headers/import library:
  - **Windows** — use the bundled `OpenCL SDK/` folder (headers + `OpenCL.lib`), or a vendor SDK.
  - **Linux** — the vendor ICD (e.g. installed with the NVIDIA/CUDA driver) plus
    OpenCL headers. On Debian/Ubuntu: `sudo apt install ocl-icd-opencl-dev`.
    On an HPC cluster, loading the CUDA module usually provides `libOpenCL`.

---

## Build

The CMake project root is `src/`, and binaries are written to `bin/`.

### Linux (system OpenCL)

```bash
cmake -S src -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

If CMake can't find OpenCL, point it at your install, e.g.:

```bash
cmake -S src -B build -DCMAKE_BUILD_TYPE=Release \
      -DOpenCL_INCLUDE_DIR=/usr/local/cuda/include \
      -DOpenCL_LIBRARY=/usr/lib/x86_64-linux-gnu/libOpenCL.so
```

### Windows (bundled SDK, Visual Studio toolchain)

From the project root, in a *Developer* PowerShell / Command Prompt:

```powershell
cmake -S src -B build ^
      -DOpenCL_INCLUDE_DIR="OpenCL SDK/include" ^
      -DOpenCL_LIBRARY="OpenCL SDK/lib/x64/OpenCL.lib"
cmake --build build --config Release
```

(Use `lib/x86/OpenCL.lib` for a 32-bit build.)

All executables land in `bin/`, each with a copy of `patternKernels.ocl` alongside.

---

## Run

Start by listing the OpenCL platforms and devices on the machine:

```bash
cd bin
./deviceQuery
```

Then run any variant. Every executable shares the same flags:

| Flag | Meaning | Default |
|---|---|---|
| `-p <id>` | platform index | 0 |
| `-d <id>` | device index | 0 |
| `-s <N>`  | history size N | 1000000 |
| `-e <off>`| plant a perfect match at offset `off` (early-exit experiment); `-1` = none | -1 |
| `-h`      | help | — |

Examples:

```bash
./naive -s 1000000              # baseline on default device
./all   -p 0 -d 0 -s 2000000    # every variant, picking platform 0 / device 0
./earlyExit -s 1000000 -e 500000  # plant a match at offset 500000, test early termination
./probes -s 4000000             # memory-only vs compute-only roofline probes
```

Each run prints timing/verification to the console and writes its CSV
(`naive_results.csv`, `all_results.csv`, `probes_results.csv`, …) into `bin/`.

### Targets

| Target (binary) | Source | Output CSV |
|---|---|---|
| `deviceQuery` | `src/deviceQuery` | — |
| `naive` | `src/naive` | `naive_results.csv` |
| `constant` | `src/constant` | `constant_results.csv` |
| `local` | `src/local` | `local_results.csv` |
| `multiElem` | `src/multiElem` | `multiElem_results.csv` |
| `vec2` | `src/vec2` | `vec2_results.csv` |
| `probes` | `src/probes` | `probes_results.csv` |
| `earlyExit` | `src/earlyExit` | `earlyExit_results.csv` |
| `patternAll` | `src/all` | `all_results.csv` |

> The `all` directory builds the binary `patternAll` — `all` is a reserved CMake/Make
> target name, so it can't be reused for an executable.

---

## Notes

- M (query length) is fixed at 1000 in `common.hpp`; N is the variable you sweep with `-s`.
- Throughput is reported as GFLOP/s (`(N−M)·M·6` FLOPs) and GB/s (two streams × 4 B).
- Results are deterministic across runs (fixed RNG seed), which is what makes the
  GPU-vs-CPU correctness check meaningful.
