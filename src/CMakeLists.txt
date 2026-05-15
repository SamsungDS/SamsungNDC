add_library(memory_obj OBJECT memory.c)
target_include_directories(memory_obj PRIVATE
    ${PROJECT_SOURCE_DIR}/include
)

set(DEBUG "OFF" CACHE STRING "Enable debugging mode")
if (DEBUG STREQUAL "ON")
    target_compile_definitions(memory_obj PRIVATE NDC_API_DEBUG)
endif()

target_compile_options(memory_obj PRIVATE -mclflushopt)

target_sources(ndc PRIVATE
    platform.c
    device.c
    context.c
    module.c
    function.c
    log.c
    cxl_mem.c
    sha256.c
    alloc_list.c
)

target_link_libraries(ndc PRIVATE
    $<TARGET_OBJECTS:memory_obj>
)
