cmake_minimum_required(VERSION 3.21)
project(InstallZ3)

include(ExternalProject)

urd_source(URD_Z3_GIT_REPOSITORY z3 repository)
urd_source(URD_Z3_GIT_TAG z3 revision)

message(STATUS "Dependency \"z3\"...")

# Attempt to find the installed Z3 library
find_package(Z3 QUIET CONFIG PATHS ${CMAKE_INSTALL_PREFIX} NO_DEFAULT_PATH)

if (NOT Z3_FOUND)
    list(APPEND CMAKE_ARGS
            -DCMAKE_BUILD_TYPE=${BUILD_TYPE}
            -DCMAKE_INSTALL_PREFIX=${CMAKE_INSTALL_PREFIX}
            -DCMAKE_INSTALL_LIBDIR=${CMAKE_INSTALL_LIBDIR}
            -DCMAKE_POSITION_INDEPENDENT_CODE=ON
            -DCMAKE_INSTALL_RPATH=${URD_DEPENDENCY_INSTALL_RPATH}
            -DZ3_BUILD_LIBZ3_SHARED=ON
            -DZ3_BUILD_EXECUTABLE=OFF
            -DZ3_BUILD_TEST_EXECUTABLES=OFF
            -DZ3_ENABLE_EXAMPLE_TARGETS=OFF
            -DZ3_BUILD_PYTHON_BINDINGS=OFF
            -DZ3_BUILD_DOCUMENTATION=OFF
            -DZ3_USE_LIB_GMP=OFF
    )

    message(STATUS "Preparing external project \"z3\" with args:")
    foreach(CMAKE_ARG ${CMAKE_ARGS})
        message(STATUS "-- ${CMAKE_ARG}")
    endforeach()
    ExternalProject_Add(
        z3
        GIT_REPOSITORY ${URD_Z3_GIT_REPOSITORY}
        GIT_TAG ${URD_Z3_GIT_TAG}
        PREFIX ${CMAKE_BINARY_DIR}/z3
        STAMP_DIR ${CMAKE_BINARY_DIR}/z3/stamp/${URD_Z3_GIT_TAG}
        STEP_TARGETS download
        UPDATE_COMMAND ""
        CMAKE_ARGS ${CMAKE_ARGS}
    )
else()
    message(STATUS "z3 is already installed.")
endif()
