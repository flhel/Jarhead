cmake_minimum_required(VERSION 4.4)
project(Jarhead C)

set(CMAKE_C_STANDARD 23)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

add_executable(Jarhead
        src/main.c
        src/config.c
        src/rng.c
        src/network.c
        src/csv_log.c
        src/learning.c
        src/homeostasis.c
        src/experiment.c
        src/dormant_pool.c
        src/exploration.c
)

if (MSVC)
    target_compile_options(Jarhead PRIVATE /W4)
    # AddressSanitizer is available with MSVC; enable it manually if wanted:
    # target_compile_options(Jarhead PRIVATE /fsanitize=address)
else ()
    # Note: the CLion-bundled MinGW gcc does not support AddressSanitizer,
    # so it is intentionally not enabled here.
    target_compile_options(Jarhead PRIVATE -Wall -Wextra -Wpedantic)
    target_link_libraries(Jarhead PRIVATE m)
endif ()
