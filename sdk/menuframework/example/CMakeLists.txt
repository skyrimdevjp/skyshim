cmake_minimum_required(VERSION 3.21)
project(SkyshimMenuExample LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(${PROJECT_NAME} SHARED plugin.cpp)

include("${CMAKE_CURRENT_LIST_DIR}/../cmake/SkyshimMenuFramework.cmake")
addMenuFramework(${PROJECT_NAME})
