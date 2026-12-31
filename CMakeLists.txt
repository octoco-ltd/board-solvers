cmake_minimum_required(VERSION 3.20)
project(board_solvers LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
find_package(Threads REQUIRED)

# Every solver is one source file with the headers beside it. No other libraries.
foreach(solver dc net)
  add_executable(${solver} src/${solver}.cpp)
  target_link_libraries(${solver} PRIVATE Threads::Threads)
  if(NOT MSVC)
    # The answers have to be the same with every compiler: no fused multiply-add behind our back.
    target_compile_options(${solver} PRIVATE -ffp-contract=off)
  endif()
endforeach()

install(TARGETS dc net)

# The exam builds the solvers itself, once with each compiler it is given.
enable_testing()
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  add_test(NAME exam COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/exam/run --second --offline)
endif()
