add_library(report STATIC
    work_log.cpp
    receipts.cpp
)

target_include_directories(report PUBLIC
    ${PROJECT_SOURCE_DIR}/include
    ${libharu_SOURCE_DIR}/include
    ${libharu_BINARY_DIR}/include
)

target_link_libraries(report
    storage
    hpdf
    pdfio
    png_static
)
