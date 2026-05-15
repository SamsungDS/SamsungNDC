cmake_minimum_required(VERSION 3.13)
project(ndc-api)

find_package(OpenSSL REQUIRED)

add_library(ndc SHARED)

target_include_directories(ndc PUBLIC include)

target_link_libraries(ndc PRIVATE OpenSSL::Crypto)

add_subdirectory(src)

if (NOT DEFINED REGION_SRC)
    set(REGION_SRC "CXL"
            CACHE STRING "Region Info. Source: IOMEM or CXL (default CXL)"
       )
endif()

if(REGION_SRC STREQUAL "IOMEM")
    target_compile_definitions(ndc PRIVATE REGION_SRC_IOMEM)
elseif(REGION_SRC STREQUAL "CXL")
    target_compile_definitions(ndc PRIVATE REGION_SRC_CXL)
endif()

target_compile_options(ndc PRIVATE -mclflushopt)
