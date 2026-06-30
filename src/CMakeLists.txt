cmake_minimum_required(VERSION 3.10)
project(AliAhmadFinalProject CXX)

set(CMAKE_CONFIGURATION_TYPES "Debug;Release")

find_package(OpenCL REQUIRED)

set( CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/../bin )


add_subdirectory(deviceQuery)
add_subdirectory(naive)
add_subdirectory(constant)
add_subdirectory(local)
add_subdirectory(multiElem)
add_subdirectory(vec2)
add_subdirectory(probes)
add_subdirectory(earlyExit)
add_subdirectory(all)     