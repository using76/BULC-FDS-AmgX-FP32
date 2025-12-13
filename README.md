# FDS-AMGX: Mixed Precision GPU Solver Integration

## Overview
**FDS-AMGX** is an advanced fork of the Fire Dynamics Simulator (FDS) integrated with NVIDIA's AMGX library to accelerate the pressure Poisson solver using GPUs. 

This project features a **Novel Mixed Precision (FP32+FP64) Iterative Refinement Algorithm** that achieves:
- **High Performance**: Utilizing FP32 arithmetic on the GPU (NVIDIA AMGX) for the computationally intensive linear system solve.
- **High Accuracy**: Utilizing FP64 arithmetic on the CPU (OpenMP) for residual calculation and solution updates to ensure numerical stability equivalent to double precision.

This implementation allows FDS to run significantly faster on consumer and enterprise GPUs (e.g., RTX 4090, A100) while maintaining the physics-grade accuracy required for fire dynamics simulations.

## Key Features
- **GPU Acceleration**: Offloads the pressure solver (Pressure Poisson Equation) to NVIDIA GPUs using AMGX.
- **Mixed Precision Iterative Refinement**:
    - **Outer Loop (CPU/FP64)**: Computes $r = b - Ax$ and $x = x + \delta$ in double precision (parallelized with OpenMP).
    - **Inner Solver (GPU/FP32)**: Solves $A \delta = r$ in single precision using AMGX (`dFFI` mode).
- **Stability**: Prevents numerical instability common in pure FP32 solvers by strictly correcting errors in FP64.
- **Memory Optimized**: Uses `/heap-arrays` to handle large simulations without stack overflows.

## Requirements
- **OS**: Windows (tested), Linux (compatible)
- **Compiler**: Intel oneAPI (ifx/ifort) and MSVC (cl.exe)
- **Libraries**:
    - NVIDIA CUDA Toolkit (v11.x or higher)
    - NVIDIA AMGX Library (built with `dFFI` support)
    - Intel MPI Protocol

## Build Instructions (Windows)

1.  **Prerequisites**:
    - Install Intel oneAPI Base & HPC Toolkits.
    - Install Visual Studio 2022 with C++ Desktop Development.
    - Install CUDA Toolkit.
    - Build AMGX library (Shared, Release).

2.  **Configuration**:
    - Ensure `AMGX_DIR` in `CMakeLists.txt` points to your AMGX build.
    - Set environment variables via `oneAPI\setvars.bat`.

3.  **Build**:
    ```cmd
    mkdir build
    cd build
    cmake -G "NMake Makefiles" .. -DCMAKE_BUILD_TYPE=Release
    cmake --build . --config Release
    ```

## Usage
Run with MPI:
```cmd
mpiexec -n <NUM_PROCESSES> fds_amgx.exe <INPUT_FILE>.fds
```
*Note: Ensure `amgxsh.dll` is in the same directory or PATH.*

## License
**GNU Affero General Public License v3.0 (AGPL-3.0)**

This program is free software: you can redistribute it and/or modify it under the terms of the GNU Affero General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU Affero General Public License for more details.

**Commercial Use**: You are free to use this software for commercial purposes. However, if you distribute this software or make its functionality available to users over a network (e.g., as a web service, SaaS), **you must release your source code** under the same AGPLv3 license. This ensures that improvements and modifications remain open to the community.
