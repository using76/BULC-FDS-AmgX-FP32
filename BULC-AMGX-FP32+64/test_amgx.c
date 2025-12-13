#include <stdio.h>
#include <stdlib.h>
#include "amgx_c.h"

int main() {
    printf("Starting AMGX Test...\n");
    
    AMGX_Mode mode = AMGX_mode_dDDI; 
    AMGX_config_handle config;
    AMGX_resources_handle rsrc;
    AMGX_solver_handle solver;
    AMGX_matrix_handle A;
    AMGX_vector_handle b, x;

    AMGX_initialize();
    // AMGX_initialize_plugins(); // deprecated

    printf("AMGX Initialized.\n");

    AMGX_config_create(&config, "config_version=2, solver=FGMRES, preconditioner=BLOCK_JACOBI, exception_handling=1");
    printf("Config Created.\n");

    AMGX_resources_create_simple(&rsrc, config);
    printf("Resources Created.\n");

    AMGX_solver_create(&solver, rsrc, mode, config);
    printf("Solver Created.\n");

    AMGX_matrix_create(&A, rsrc, mode);
    AMGX_vector_create(&b, rsrc, mode);
    AMGX_vector_create(&x, rsrc, mode);
    printf("Matrix/Vectors Created.\n");

    // Create a simple diagonal matrix
    int n = 10;
    int nnz = 10;
    int col_indices[10];
    int row_offsets[11];
    double values[10];
    double rhs[10];
    double sol[10];

    for(int i=0; i<n; i++) {
        col_indices[i] = i;
        row_offsets[i] = i;
        values[i] = 2.0;
        rhs[i] = 2.0;
        sol[i] = 0.0;
    }
    row_offsets[n] = n;

    AMGX_matrix_upload_all(A, n, nnz, 1, 1, row_offsets, col_indices, values, NULL);
    AMGX_vector_upload(b, n, 1, rhs);
    AMGX_vector_upload(x, n, 1, sol);
    printf("Data Uploaded.\n");

    AMGX_solver_setup(solver, A);
    printf("Solver Setup.\n");

    AMGX_solver_solve(solver, b, x);
    printf("Solved.\n");

    AMGX_vector_download(x, sol);
    printf("Solution: %f (Expected 1.0)\n", sol[0]);

    AMGX_solver_destroy(solver);
    AMGX_matrix_destroy(A);
    AMGX_vector_destroy(b);
    AMGX_vector_destroy(x);
    AMGX_resources_destroy(rsrc);
    AMGX_config_destroy(config);
    AMGX_finalize();

    printf("Done.\n");
    return 0;
}
