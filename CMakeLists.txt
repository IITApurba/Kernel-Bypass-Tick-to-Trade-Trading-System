cmake_minimum_required(VERSION 3.20)
project(tick_to_trade VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(T2T_WITH_DPDK "Build the DPDK poll-mode transport (Linux)" OFF)
option(T2T_NATIVE "Optimise for the build machine's CPU" ON)

