set(my_include_dirs
    ${CMAKE_CURRENT_SOURCE_DIR}/../../include
    ${CMAKE_CURRENT_SOURCE_DIR}/../common)

add_executable(naive naive.cpp ../patternKernels.ocl)

target_include_directories(naive PRIVATE ${OpenCL_INCLUDE_DIRS} ${my_include_dirs})
target_link_libraries(naive ${OpenCL_LIBRARIES})

# copy the shared kernel file next to the executable and into the build dir
add_custom_command(TARGET naive POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_CURRENT_SOURCE_DIR}/../patternKernels.ocl
            $<TARGET_FILE_DIR:naive>/patternKernels.ocl)
add_custom_command(TARGET naive POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_CURRENT_SOURCE_DIR}/../patternKernels.ocl
            ${CMAKE_CURRENT_BINARY_DIR}/patternKernels.ocl)
