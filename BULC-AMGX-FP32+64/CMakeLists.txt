cmake_minimum_required(VERSION 3.24 FATAL_ERROR)

project(
    fds_amgx
    VERSION 6.9.1
    LANGUAGES Fortran C CXX
)

# Enable Fortran and C
enable_language(Fortran C CXX)

# Options
option(USE_OPENMP "Use OpenMP" ON)
option(USE_MPI "Use MPI" ON)

# Source Directory
set(FDS_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")

# --- AMGX Setup ---
# Allow user to specify AMGX_DIR
set(AMGX_DIR "C:/Users/ji/Documents/amgX_inside_FP32/AMGX-main/AMGX-main" CACHE PATH "Path to AMGX root directory")
include_directories("${AMGX_DIR}/include")
link_directories("${AMGX_DIR}/build") # Assuming build output is here, or user needs to point to it

# Find AMGX Library
find_library(AMGX_LIB NAMES amgxsh amgx PATHS "${AMGX_DIR}/build_shared/Release" "${AMGX_DIR}/build/Release" "${AMGX_DIR}/build" "${AMGX_DIR}/lib" NO_DEFAULT_PATH)
if (NOT AMGX_LIB)
    message(WARNING "AMGX library not found in ${AMGX_DIR}. Please set AMGX_DIR correctly or ensure AMGX is built.")
else()
    message(STATUS "Found AMGX Library: ${AMGX_LIB}")
endif()

# --- MPI Setup ---
find_package(MPI)

if (NOT MPI_Fortran_FOUND AND WIN32)
    message(STATUS "MPI_Fortran not found by FindMPI, attempting manual Intel MPI configuration...")
    set(INTEL_MPI_ROOT "C:/Program Files (x86)/Intel/oneAPI/mpi/latest")
    if (EXISTS "${INTEL_MPI_ROOT}/lib/impi.lib")
        set(MPI_Fortran_LIBRARIES "${INTEL_MPI_ROOT}/lib/impi.lib")
        set(MPI_Fortran_INCLUDE_DIRS "${INTEL_MPI_ROOT}/include")
        set(MPI_Fortran_FOUND TRUE)
        message(STATUS "Found Intel MPI manually: ${MPI_Fortran_LIBRARIES}")
        
        # Define the target if it doesn't exist so the rest of the script works
        if (NOT TARGET MPI::MPI_Fortran)
            add_library(MPI::MPI_Fortran UNKNOWN IMPORTED)
            set_target_properties(MPI::MPI_Fortran PROPERTIES
                IMPORTED_LOCATION "${MPI_Fortran_LIBRARIES}"
                INTERFACE_INCLUDE_DIRECTORIES "${MPI_Fortran_INCLUDE_DIRS}"
            )
        endif()
    else()
        message(FATAL_ERROR "Could not find Intel MPI at ${INTEL_MPI_ROOT}")
    endif()
endif()

# --- OpenMP Setup ---
if (USE_OPENMP)
    find_package(OpenMP REQUIRED)
endif()

# --- Sources ---
# FDS Sources (excluding main.f90 initially to avoid clashes if we restructure, but usually main.f90 is the entry)
# We list specific files to control order if needed, or use the list from original CMakeLists.txt
# Note: pres.f90 and others are in Source/
set(FDS_SRCS
    ${FDS_SOURCE_DIR}/prec.f90
    ${FDS_SOURCE_DIR}/cons.f90
    ${FDS_SOURCE_DIR}/chem.f90
    ${FDS_SOURCE_DIR}/prop.f90
    ${FDS_SOURCE_DIR}/devc.f90
    ${FDS_SOURCE_DIR}/type.f90
    ${FDS_SOURCE_DIR}/data.f90
    ${FDS_SOURCE_DIR}/mesh.f90
    ${FDS_SOURCE_DIR}/func.f90
    ${FDS_SOURCE_DIR}/gsmv.f90
    ${FDS_SOURCE_DIR}/smvv.f90
    ${FDS_SOURCE_DIR}/rcal.f90
    ${FDS_SOURCE_DIR}/turb.f90
    ${FDS_SOURCE_DIR}/soot.f90
    ${FDS_SOURCE_DIR}/pois.f90
    ${FDS_SOURCE_DIR}/geom.f90
    ${FDS_SOURCE_DIR}/ccib.f90
    ${FDS_SOURCE_DIR}/radi.f90
    ${FDS_SOURCE_DIR}/part.f90
    ${FDS_SOURCE_DIR}/vege.f90
    ${FDS_SOURCE_DIR}/ctrl.f90
    ${FDS_SOURCE_DIR}/hvac.f90
    ${FDS_SOURCE_DIR}/mass.f90
    ${FDS_SOURCE_DIR}/imkl.f90
    ${FDS_SOURCE_DIR}/wall.f90
    ${FDS_SOURCE_DIR}/fire.f90
    ${FDS_SOURCE_DIR}/velo.f90
    ${FDS_SOURCE_DIR}/pres.f90
    ${FDS_SOURCE_DIR}/init.f90
    ${FDS_SOURCE_DIR}/dump.f90
    ${FDS_SOURCE_DIR}/read.f90
    ${FDS_SOURCE_DIR}/divg.f90
    ${FDS_SOURCE_DIR}/main.f90
)

# New Sources
set(AMGX_SRCS
    amgx_mod.f90
    amgx_wrapper.c
)

# --- Executable ---
# --- CUDA ---
find_package(CUDAToolkit REQUIRED)

# --- C Wrapper Library ---
add_library(amgx_c_wrapper STATIC amgx_wrapper.c)
target_include_directories(amgx_c_wrapper PRIVATE "${AMGX_DIR}/include" ${CUDAToolkit_INCLUDE_DIRS})
target_link_libraries(amgx_c_wrapper PRIVATE CUDA::cudart)

# --- Executable (Fortran Only Sources) ---
add_executable(fds_amgx ${FDS_SRCS} amgx_mod.f90)
set_target_properties(fds_amgx PROPERTIES LINKER_LANGUAGE Fortran) 

# Link C library
target_link_libraries(fds_amgx PRIVATE amgx_c_wrapper)

# --- Include Directories ---
target_include_directories(fds_amgx PRIVATE ${FDS_SOURCE_DIR} "${AMGX_DIR}/include")

# --- Link Libraries ---
target_link_libraries(fds_amgx PRIVATE MPI::MPI_Fortran)
if (USE_OPENMP)
    target_link_libraries(fds_amgx PRIVATE OpenMP::OpenMP_Fortran)
endif()
if (AMGX_LIB)
    target_link_libraries(fds_amgx PRIVATE ${AMGX_LIB})
endif()

# Windows specific
if(WIN32)
    set_target_properties(fds_amgx PROPERTIES LINK_FLAGS "/STACK:500000000") # Increase stack size just in case
endif()

# Compiler flags (copied from original)
if (CMAKE_Fortran_COMPILER_ID STREQUAL "Intel" OR CMAKE_Fortran_COMPILER_ID STREQUAL "IntelLLVM")
    target_compile_options(fds_amgx PRIVATE -fpp)
    # Enforce Dynamic Runtime
    if(WIN32)
       # C / C++ Flags: /MD (Multi-threaded DLL)
       set(CMAKE_C_FLAGS_RELEASE "${CMAKE_C_FLAGS_RELEASE} /MD")
       set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} /MD")
       
       # Fortran Flags: /libs:dll /threads (Multi-threaded DLL), /heap-arrays (Move arrays to heap)
       # Note: IntelLLVM uses similar flags or compatible defaults, but explicit is safer.
       target_compile_options(fds_amgx PRIVATE /libs:dll /threads /heap-arrays)
    endif()
endif()

if(MSVC)
    # Ensure C/C++ targets use /MD
    set_property(TARGET amgx_c_wrapper PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
endif()
