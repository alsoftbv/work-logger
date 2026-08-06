cmake_minimum_required(VERSION 3.15)

project(work-logger
        VERSION 0.2.0
        DESCRIPTION "Work logging tool for freelancers"
        LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
cmake_policy(SET CMP0077 NEW)

include(FetchContent)

FetchContent_Declare(
    cli11
    QUIET
    GIT_REPOSITORY https://github.com/CLIUtils/CLI11.git
    GIT_TAG v2.5.0
)

FetchContent_Declare(
    json
    QUIET
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
)

FetchContent_Declare(
    libharu
    QUIET
    GIT_REPOSITORY https://github.com/libharu/libharu.git
    GIT_TAG v2.4.4
)

set(LIBHPDF_STATIC ON CACHE BOOL "" FORCE)
set(LIBHPDF_SHARED OFF CACHE BOOL "" FORCE)
set(CMAKE_DISABLE_FIND_PACKAGE_PNG ON)

FetchContent_Declare(
    sqlitecpp
    QUIET
    GIT_REPOSITORY https://github.com/SRombauts/SQLiteCpp.git
    GIT_TAG 3.3.2
)

set(SQLITECPP_INTERNAL_SQLITE ON CACHE BOOL "" FORCE)
set(SQLITECPP_RUN_CPPLINT OFF CACHE BOOL "" FORCE)
set(SQLITECPP_RUN_CPPCHECK OFF CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(cli11 json libharu sqlitecpp)

option(BUILD_TESTING "Build tests" OFF)

add_subdirectory(app)
add_subdirectory(src)

if(BUILD_TESTING)
    FetchContent_Declare(
        googletest
        QUIET
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG v1.14.0
    )
    FetchContent_MakeAvailable(googletest)
    enable_testing()
    add_subdirectory(tests)
endif()

