set(my_include_dirs
    ${CMAKE_CURRENT_SOURCE_DIR}/../../include
    ${CMAKE_CURRENT_SOURCE_DIR}/../common)

add_executable(multiElem multiElem.cpp ../patternKernels.ocl)

target_include_directories(multiElem PRIVATE ${OpenCL_INCLUDE_DIRS} ${my_include_dirs})
target_link_libraries(multiElem ${OpenCL_LIBRARIES})

# copy the shared kernel file next to the executable and into the build dir
add_custom_command(TARGET multiElem POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_CURRENT_SOURCE_DIR}/../patternKernels.ocl
            $<TARGET_FILE_DIR:multiElem>/patternKernels.ocl)
add_custom_command(TARGET multiElem POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_CURRENT_SOURCE_DIR}/../patternKernels.ocl
            ${CMAKE_CURRENT_BINARY_DIR}/patternKernels.ocl)
