cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED CMAKE_CXX_COMPILER)
    set(CMAKE_CXX_COMPILER clang++)
endif()

project(LC3-Utils LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(lc3 INTERFACE)
target_compile_features(lc3 INTERFACE cxx_std_20)
target_include_directories(lc3 INTERFACE include)

add_executable(LC3-Utils src/main.cpp)
target_link_libraries(LC3-Utils PRIVATE lc3)

include(CTest)
if(BUILD_TESTING)
    add_executable(lc3-vm-tests tests/vm.cpp)
    target_link_libraries(lc3-vm-tests PRIVATE lc3)
    add_test(NAME lc3-vm COMMAND lc3-vm-tests)
    set_tests_properties(lc3-vm PROPERTIES TIMEOUT 5)
endif()
