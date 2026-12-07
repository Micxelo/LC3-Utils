cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED CMAKE_CXX_COMPILER)
    set(CMAKE_CXX_COMPILER clang++)
endif()

project(LC3-Utils LANGUAGES CXX)

add_executable(LC3-Utils src/main.cpp)
target_include_directories(LC3-Utils PRIVATE include)
set_target_properties(LC3-Utils PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS NO
)
