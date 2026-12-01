file(GLOB HEADER_LIST CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/include/mail/*.hpp")
file(GLOB SOURCE_LIST "*.cpp")

add_library(mail ${SOURCE_LIST} ${HEADER_LIST})

target_include_directories(mail PUBLIC ${CMAKE_SOURCE_DIR}/include)

target_compile_features(mail PUBLIC cxx_std_17)
