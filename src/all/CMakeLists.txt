set(my_include_dirs
    ${CMAKE_CURRENT_SOURCE_DIR}/../../include
    ${CMAKE_CURRENT_SOURCE_DIR}/../common)

# NOTE: the target/exe is named 'patternAll' because 'all' is a reserved build target.
add_executable(patternAll all.cpp ../patternKernels.ocl)

target_include_directories(patternAll PRIVATE ${OpenCL_INCLUDE_DIRS} ${my_include_dirs})
target_link_libraries(patternAll ${OpenCL_LIBRARIES})

add_custom_command(TARGET patternAll POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_CURRENT_SOURCE_DIR}/../patternKernels.ocl
            $<TARGET_FILE_DIR:patternAll>/patternKernels.ocl)
add_custom_command(TARGET patternAll POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_CURRENT_SOURCE_DIR}/../patternKernels.ocl
            ${CMAKE_CURRENT_BINARY_DIR}/patternKernels.ocl)
