cmake_minimum_required(VERSION 3.10)
project(hydra C)

set(CMAKE_C_STANDARD 23)

add_executable(start_hydra start_hydra.c)
target_link_libraries(start_hydra pthread)
