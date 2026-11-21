cmake_minimum_required(VERSION 3.15)

project(work-logger
        VERSION 0.2.0
        DESCRIPTION "Work logging tool for freelancers"
        LANGUAGES C CXX)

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

FetchContent_Declare(
    pdfio
    QUIET
    GIT_REPOSITORY https://github.com/michaelrsweet/pdfio.git
    GIT_TAG v1.5.4
)

FetchContent_Declare(
    libpng
    QUIET
    GIT_REPOSITORY https://github.com/pnggroup/libpng.git
    GIT_TAG v1.6.47
)

set(PNG_SHARED OFF CACHE BOOL "" FORCE)
set(PNG_STATIC ON CACHE BOOL "" FORCE)
set(PNG_TESTS OFF CACHE BOOL "" FORCE)
set(PNG_TOOLS OFF CACHE BOOL "" FORCE)
set(PNG_FRAMEWORK OFF CACHE BOOL "" FORCE)
set(SKIP_INSTALL_ALL ON CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(cli11 json libharu sqlitecpp pdfio libpng)

find_package(ZLIB REQUIRED)

add_library(pdfio STATIC
    ${pdfio_SOURCE_DIR}/pdfio-aes.c
    ${pdfio_SOURCE_DIR}/pdfio-array.c
    ${pdfio_SOURCE_DIR}/pdfio-common.c
    ${pdfio_SOURCE_DIR}/pdfio-content.c
    ${pdfio_SOURCE_DIR}/pdfio-crypto.c
    ${pdfio_SOURCE_DIR}/pdfio-dict.c
    ${pdfio_SOURCE_DIR}/pdfio-file.c
    ${pdfio_SOURCE_DIR}/pdfio-md5.c
    ${pdfio_SOURCE_DIR}/pdfio-object.c
    ${pdfio_SOURCE_DIR}/pdfio-page.c
    ${pdfio_SOURCE_DIR}/pdfio-rc4.c
    ${pdfio_SOURCE_DIR}/pdfio-sha256.c
    ${pdfio_SOURCE_DIR}/pdfio-stream.c
    ${pdfio_SOURCE_DIR}/pdfio-string.c
    ${pdfio_SOURCE_DIR}/pdfio-token.c
    ${pdfio_SOURCE_DIR}/pdfio-value.c
    ${pdfio_SOURCE_DIR}/ttf.c
)
target_include_directories(pdfio PUBLIC ${pdfio_SOURCE_DIR})
target_link_libraries(pdfio PUBLIC ZLIB::ZLIB)
if(NOT WIN32)
    target_link_libraries(pdfio PUBLIC m)
endif()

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

