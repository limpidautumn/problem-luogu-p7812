cmake_minimum_required(VERSION 3.16)
project(problem-luogu-p7812 VERSION 0.0.0 LANGUAGES CXX)

# Disable compiler-specific extensions.
set(CMAKE_CXX_EXTENSIONS OFF)

# Export compile command for clangd and other tools.
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Threads for std::thread.
find_package(Threads REQUIRED)

# Shared compile/link flags.
add_library(algorithm_options INTERFACE)
target_compile_options(
  algorithm_options
  INTERFACE
    "-Wall;-Wextra;-pedantic-errors"
    # Debug: strict warnings + ASan/UBSan.
    "$<$<CONFIG:Debug>:-O2;-g;-Werror;-D_GLIBCXX_ASSERTIONS;-fno-omit-frame-pointer;-fsanitize=address,undefined;-fno-sanitize-recover=all>"
    # Release: optimize.
    "$<$<CONFIG:Release>:-O3>"
)
# Debug sanitizer link flags.
target_link_options(
  algorithm_options
  INTERFACE "$<$<CONFIG:Debug>:-fsanitize=address,undefined>"
)
target_link_libraries(algorithm_options INTERFACE Threads::Threads)

# Shared headers (include/p7812.hpp).
target_include_directories(
  algorithm_options INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

# One executable per src subdirectory.
file(GLOB algorithm_dirs CONFIGURE_DEPENDS "src/*")
foreach(dir IN LISTS algorithm_dirs)
  get_filename_component(algorithm "${dir}" NAME)
  file(GLOB sources CONFIGURE_DEPENDS "${dir}/*.cpp")

  add_executable("${algorithm}" ${sources})
  target_compile_features("${algorithm}" PRIVATE cxx_std_17)
  target_link_libraries("${algorithm}" PRIVATE algorithm_options)
endforeach()

# Third-party dependencies.
include(FetchContent)

# Reuse a local stlam checkout when present, so the build works offline.
if(NOT FETCHCONTENT_SOURCE_DIR_STLAM)
  set(_stlam_local "$ENV{HOME}/repo/self-tuning-lam-annealing-cpp")
  if(EXISTS "${_stlam_local}/CMakeLists.txt")
    set(FETCHCONTENT_SOURCE_DIR_STLAM "${_stlam_local}")
  endif()
endif()

# stlam::stlam
FetchContent_Declare(
  stlam
  GIT_REPOSITORY git@github.com:limpidautumn/self-tuning-lam-annealing-cpp.git
  GIT_TAG v0.1.0
)
FetchContent_MakeAvailable(stlam)
target_link_libraries(sa_stlam PRIVATE stlam::stlam)
target_link_libraries(alns PRIVATE stlam::stlam)
