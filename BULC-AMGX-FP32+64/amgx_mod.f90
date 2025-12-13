MODULE AMGX_MOD
    USE ISO_C_BINDING
    IMPLICIT NONE

    INTERFACE
        SUBROUTINE amgx_init_c() BIND(C, NAME="amgx_init_c")
        END SUBROUTINE amgx_init_c

        SUBROUTINE amgx_finalize_c() BIND(C, NAME="amgx_finalize_c")
        END SUBROUTINE amgx_finalize_c

        SUBROUTINE amgx_solve_c(n, nnz, row_offsets, col_indices, values, rhs, sol) BIND(C, NAME="amgx_solve_c")
            IMPORT :: C_INT, C_DOUBLE
            INTEGER(C_INT), VALUE :: n
            INTEGER(C_INT), VALUE :: nnz
            INTEGER(C_INT), DIMENSION(*) :: row_offsets
            INTEGER(C_INT), DIMENSION(*) :: col_indices
            REAL(C_DOUBLE), DIMENSION(*) :: values
            REAL(C_DOUBLE), DIMENSION(*) :: rhs
            REAL(C_DOUBLE), DIMENSION(*) :: sol
        END SUBROUTINE amgx_solve_c
    END INTERFACE

END MODULE AMGX_MOD
