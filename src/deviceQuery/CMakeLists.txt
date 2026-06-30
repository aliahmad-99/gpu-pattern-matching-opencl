set(sources deviceQuery.cpp)
set(headers ../../include/JC/openCLUtil.hpp)
set(my_include_dirs ${CMAKE_CURRENT_SOURCE_DIR}/../../include)

add_executable(deviceQuery ${sources} ${headers})

target_include_directories(deviceQuery PRIVATE 
    ${OpenCL_INCLUDE_DIRS}
    ${my_include_dirs})

target_link_libraries(deviceQuery ${OpenCL_LIBRARIES})
