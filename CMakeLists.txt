cmake_minimum_required(VERSION 3.20)
project(reduce_scatter CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Shared sources used by both targets
set(COMMON_SOURCES
    worker.cpp
    reduce_scatter.cpp
    network.cpp
    io.cpp
    sysinfo.cpp)

# Correctness / functional binary
add_executable(reduce_scatter
    main.cpp
    ${COMMON_SOURCES}
    # Headers listed for IDE indexing
    network.hpp io.hpp reduce_scatter.hpp worker.hpp sysinfo.hpp)

target_compile_options(reduce_scatter PRIVATE -O3 -march=native -Wall -Wextra)
target_link_libraries(reduce_scatter PRIVATE pthread)

# Benchmark sweep binary
add_executable(reduce_scatter_bench
    bench.cpp
    ${COMMON_SOURCES}
    # Headers listed for IDE indexing
    network.hpp io.hpp reduce_scatter.hpp worker.hpp sysinfo.hpp)

target_compile_options(reduce_scatter_bench PRIVATE -O3 -march=native -Wall -Wextra)
target_link_libraries(reduce_scatter_bench PRIVATE pthread)
