cmake_minimum_required(VERSION 4.1)
project(Hydra C)

set(CMAKE_C_STANDARD 11)

add_executable(Hydra
        "Hydra Start.c")

target_link_libraries(Hydra pthread)
