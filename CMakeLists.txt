cmake_minimum_required(VERSION 3.20)
project(board_solvers VERSION 0.1.0 LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
find_package(Threads REQUIRED)

# Each program is one source file plus headers, without other libraries.
foreach(solver dc ac circuit net compare)
  add_executable(${solver} src/${solver}.cpp)
  target_link_libraries(${solver} PRIVATE Threads::Threads)
  if(NOT MSVC)
    # No fused multiply-add, so that every compiler gives the same results.
    target_compile_options(${solver} PRIVATE -ffp-contract=off)
  endif()
endforeach()

install(TARGETS dc ac circuit net compare)

# The test suite builds the solvers itself, once with each compiler.
enable_testing()
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  add_test(NAME exam COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/exam/run --second --offline)
endif()
