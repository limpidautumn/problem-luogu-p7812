cmake_minimum_required(VERSION 3.16)
project(problem-luogu-p7812 VERSION 0.0.0 LANGUAGES CXX)

# Disable compiler-specific extensions.
set(CMAKE_CXX_EXTENSIONS OFF)

# Export compile command for clangd and other tools.
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

find_package(Threads REQUIRED)

add_library(algorithm_options INTERFACE)
target_compile_options(
  algorithm_options
  INTERFACE
    "-Wall;-Wextra;-pedantic-errors"
    "$<$<CONFIG:Debug>:-O2;-g;-Werror;-D_GLIBCXX_ASSERTIONS;-fno-omit-frame-pointer;-fsanitize=address,undefined;-fno-sanitize-recover=all>"
    "$<$<CONFIG:Release>:-O3>"
)
target_link_options(
  algorithm_options
  INTERFACE "$<$<CONFIG:Debug>:-fsanitize=address,undefined>"
)
target_link_libraries(algorithm_options INTERFACE Threads::Threads)

file(GLOB algorithm_dirs CONFIGURE_DEPENDS "src/*")
foreach(dir IN LISTS algorithm_dirs)
  get_filename_component(algorithm "${dir}" NAME)
  file(GLOB sources CONFIGURE_DEPENDS "${dir}/*.cpp")

  add_executable("${algorithm}" ${sources})
  target_include_directories("${algorithm}" PRIVATE ${sources})
  target_link_libraries("${algorithm}" PRIVATE algorithm_options)
endforeach()
