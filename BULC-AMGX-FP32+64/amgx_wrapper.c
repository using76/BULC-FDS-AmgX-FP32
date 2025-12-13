#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "amgx_c.h"
#include <cuda_runtime.h>
#include <omp.h> // Use OpenMP for Host SpMV

/* Global AMGX resources */
AMGX_Mode mode;
AMGX_config_handle config;
AMGX_resources_handle rsrc;
AMGX_solver_handle solver;
AMGX_matrix_handle A;
AMGX_vector_handle b, x;

int initialized = 0;

/* Initialize AMGX */
void amgx_init_c() {
    if (initialized) return;
    
    cudaError_t err = cudaSetDevice(0);
    if (err != cudaSuccess) {
        printf("AMGX WRAPPER ERROR: cudaSetDevice(0) failed! Error: %s\n", cudaGetErrorString(err));
        // Continue anyway to let AMGX try (or return)
    } else {
        printf("AMGX WRAPPER: cudaSetDevice(0) success.\n");
        fflush(stdout);
    }

    AMGX_SAFE_CALL(AMGX_initialize());
    
    /* 
       Mixed Precision Configuration:
       - Outer Loop: Managed manually on Host (FP64)
       - Inner Solver: AMGX dDFI (Matrix=FP64 input but used as Float? No, dDFI uses FP64 Matrix Storage but Float Solver)
         Actually, dDFI means:
         - Matrix: Double (Stored on Device)
         - Vector: Double (Stored on Device) -> Wait, dDFI usually means Double Matrix, Float Vector?
         Let's stick to dFFI for maximum speed (Float Matrix, Float Vector) since we upload fresh every time?
         No, for iterative refinement, we want dDFI or dFFI. 
         Let's use dFFI (Device, Float Matrix, Float Vector, index=Int) for inner solver speed.
         We will convert FP64 matrix to FP32 on upload.
       
       - Solver: FGMRES (Flexible GMRES) implies variable preconditioner, good for mixed precision.
       - Preconditioner: BLOCK_JACOBI (Safe, fast).
       - Tolerance: 1e-2 (Loose tolerance for inner solver to return quickly).
    */
    mode = AMGX_mode_dFFI; 

    AMGX_SAFE_CALL(AMGX_config_create(&config, "config_version=2, solver=FGMRES, preconditioner=BLOCK_JACOBI, smoother=JACOBI, exception_handling=1, monitor_residual=1, tolerance=5e-2, max_iters=50")); 

    AMGX_SAFE_CALL(AMGX_resources_create_simple(&rsrc, config));
    AMGX_SAFE_CALL(AMGX_solver_create(&solver, rsrc, mode, config));
    AMGX_SAFE_CALL(AMGX_matrix_create(&A, rsrc, mode));
    AMGX_SAFE_CALL(AMGX_vector_create(&b, rsrc, mode));
    AMGX_SAFE_CALL(AMGX_vector_create(&x, rsrc, mode));

    initialized = 1;
    printf("AMGX Initialized from C wrapper (Mode: dFFI with OpenMP Mixed Precision Loop).\n");
}

/* 
   Host SpMV (Sparse Matrix-Vector Multiplication) - FP64 
   y = A * x
   Uses OpenMP for performance.
*/
void spmv_host_fp64_omp(int n, int* row_offsets, int* col_indices, double* values, double* x, double* y) {
    #pragma omp parallel for schedule(static)
    for (int r = 0; r < n; r++) {
        double sum = 0.0;
        int start = row_offsets[r];
        int end = row_offsets[r+1];
        for (int idx = start; idx < end; idx++) {
            sum += values[idx] * x[col_indices[idx]];
        }
        y[r] = sum;
    }
}

/* 
   Mixed Precision Solve Routine 
   Implementation of Iterative Refinement:
   1. Compute Residual r = b - Ax (FP64, Host)
   2. Solve A d = r (FP32, Device)
   3. Update x = x + d (FP64, Host)
   4. Repeat until convergence.
*/
void amgx_solve_c(int n, int nnz, int* row_offsets, int* col_indices, double* values, double* rhs, double* sol) {
    if (!initialized) {
        amgx_init_c();
    }

    // --- Memory Allocation for Mixed Precision ---
    // In a production code, these should be persistent or cached to avoid malloc overhead every step.
    // For now, we malloc/free.
    double* r = (double*)malloc(n * sizeof(double));     // Residual (FP64)
    float* rhs_f = (float*)malloc(n * sizeof(float));    // Inner RHS (FP32)
    float* sol_f = (float*)malloc(n * sizeof(float));    // Inner Solution (Correction) (FP32)
    float* val_f = (float*)malloc(nnz * sizeof(float));  // Matrix Values (FP32)
    
    if (!r || !rhs_f || !sol_f || !val_f) {
        printf("AMGX WRAPPER ERROR: Initial malloc failed.\n");
        exit(1);
    }
    
    // Convert Matrix to Float (One-time allow for Inner Solver)
    // NOTE: In dFFI mode, AMGX expects Float values.
    #pragma omp parallel for schedule(static)
    for(int i=0; i<nnz; i++) val_f[i] = (float)values[i];

    // Upload Matrix (FP32)
    AMGX_SAFE_CALL(AMGX_matrix_upload_all(A, n, nnz, 1, 1, row_offsets, col_indices, val_f, NULL));
    AMGX_SAFE_CALL(AMGX_solver_setup(solver, A));

    // Iterative Refinement Parameters
    int max_outer_iters = 20;
    double target_tol = 1e-6; // FDS requires good accuracy
    double init_res_norm = 0.0;
    double curr_res_norm = 0.0;

    // Initial Residual Calculation: r = rhs - A * sol (sol is initial guess)
    spmv_host_fp64_omp(n, row_offsets, col_indices, values, sol, r);
    
    // r = rhs - r, and compute norm
    init_res_norm = 0.0;
    #pragma omp parallel for reduction(+:init_res_norm)
    for(int i=0; i<n; i++) {
        r[i] = rhs[i] - r[i];
        init_res_norm += r[i] * r[i];
    }
    init_res_norm = sqrt(init_res_norm);
    curr_res_norm = init_res_norm;

    // printf("  Iter Refine Start: Init Res Norm = %e\n", init_res_norm);

    if (init_res_norm < 1e-12) {
        // Already converged (initial guess is good)
        goto cleanup;
    }

    // --- Outer Loop ---
    for (int iter = 0; iter < max_outer_iters; iter++) {
        
        // 1. Prepare Inner System: A_f * d_f = r (d_f initial guess = 0)
        #pragma omp parallel for
        for(int i=0; i<n; i++) {
            rhs_f[i] = (float)r[i];
            sol_f[i] = 0.0f;
        }

        // 2. Solve on GPU
        AMGX_SAFE_CALL(AMGX_vector_upload(b, n, 1, rhs_f));
        AMGX_SAFE_CALL(AMGX_vector_upload(x, n, 1, sol_f));
        AMGX_SAFE_CALL(AMGX_solver_solve(solver, b, x));
        AMGX_SAFE_CALL(AMGX_vector_download(x, sol_f));

        // 3. Update Solution: sol = sol + d_f
        // 4. Update Residual: r = rhs - A * sol
        // Note: For efficiency, we could do r = r - A * d_f, but recalculating from fresh avoids drift.
        #pragma omp parallel for
        for (int i=0; i<n; i++) {
            sol[i] += (double)sol_f[i];
        }

        // Recompute Residual
        spmv_host_fp64_omp(n, row_offsets, col_indices, values, sol, r);
        
        curr_res_norm = 0.0;
        #pragma omp parallel for reduction(+:curr_res_norm)
        for(int i=0; i<n; i++) {
            r[i] = rhs[i] - r[i];
            curr_res_norm += r[i] * r[i];
        }
        curr_res_norm = sqrt(curr_res_norm);

        // printf("  Iter %d: Res Norm = %e\n", iter, curr_res_norm);
        
        if (curr_res_norm < target_tol * init_res_norm || curr_res_norm < 1e-10) {
            // Converged
            break;
        }
        
        if (isnan(curr_res_norm) || isinf(curr_res_norm)) {
             printf("AMGX WRAPPER ERROR: Divergence detected in Mixed Precision Loop!\n");
             break;
        }
    }

cleanup:
    free(r); free(rhs_f); free(sol_f); free(val_f);
}

/* Clean up */
void amgx_finalize_c() {
    if (!initialized) return;

    AMGX_solver_destroy(solver);
    AMGX_vector_destroy(x);
    AMGX_vector_destroy(b);
    AMGX_matrix_destroy(A);
    AMGX_resources_destroy(rsrc);
    AMGX_config_destroy(config);
    AMGX_finalize();
    initialized = 0;
}
