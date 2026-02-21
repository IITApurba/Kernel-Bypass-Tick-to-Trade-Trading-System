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

add_library(t2t_core STATIC
  src/common/clock.cpp
  src/common/config.cpp
  src/common/histogram.cpp
  src/common/log.cpp
  src/sys/affinity.cpp
  src/sys/huge_pages.cpp
  src/sys/shm.cpp
  src/net/dpdk_port.cpp
  src/net/headers.cpp
  src/net/port_factory.cpp
  src/net/shm_port.cpp
  src/net/tcp.cpp
  src/session/soup_session.cpp
  src/net/udp_port.cpp
  src/proto/fix.cpp
  src/proto/itch_encoder.cpp
  src/proto/ouch.cpp
  src/proto/snapshot.cpp
  src/proto/soup.cpp
  src/book/book_manager.cpp
  src/book/order_map.cpp
  src/book/price_ladder.cpp
  src/feed/arbitrator.cpp
  src/feed/feed_handler.cpp
  src/strategy/strategy.cpp
  src/risk/risk.cpp
  src/order/drop_copy.cpp
  src/order/order_manager.cpp
  src/engine/options.cpp
  src/engine/pipeline.cpp
  src/sim/exchange.cpp
  src/sim/market_gen.cpp
)

target_include_directories(t2t_core PUBLIC include)
target_compile_options(t2t_core PUBLIC -Wall -Wextra -Wpedantic -fno-strict-aliasing)

if(T2T_NATIVE)
  include(CheckCXXCompilerFlag)
  check_cxx_compiler_flag(-march=native T2T_HAS_MARCH_NATIVE)
  if(T2T_HAS_MARCH_NATIVE)
    target_compile_options(t2t_core PUBLIC -march=native)
  endif()
endif()

find_package(Threads REQUIRED)
target_link_libraries(t2t_core PUBLIC Threads::Threads)
if(UNIX AND NOT APPLE)
  target_link_libraries(t2t_core PUBLIC rt)
endif()

if(T2T_WITH_DPDK)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(DPDK REQUIRED IMPORTED_TARGET libdpdk)
  target_compile_definitions(t2t_core PUBLIC T2T_WITH_DPDK)
  target_link_libraries(t2t_core PUBLIC PkgConfig::DPDK)
endif()

add_executable(t2t_engine apps/t2t_engine.cpp)
add_executable(t2t_exchange apps/exchange_sim.cpp)
add_executable(t2t_replay apps/itch_replay.cpp)
foreach(app t2t_engine t2t_exchange t2t_replay)
  target_link_libraries(${app} PRIVATE t2t_core)
endforeach()
