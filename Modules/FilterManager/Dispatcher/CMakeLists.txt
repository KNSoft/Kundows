# Copyright (c) 2026 Kundows contributors
# SPDX-License-Identifier: MIT
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in all
# copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.

cmake_minimum_required(VERSION 3.16)
project(kfd_dispatcher LANGUAGES C)

set(standalone OFF)
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    set(standalone ON)
endif()
option(KFD_BUILD_TESTS "Build hosted contract tests" ${standalone})
option(KFD_FREESTANDING "Require a freestanding translation of the core" OFF)

add_library(kfd_dispatcher STATIC src/dispatcher.c)
target_include_directories(kfd_dispatcher PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(kfd_dispatcher PUBLIC c_std_11)
set_target_properties(kfd_dispatcher PROPERTIES C_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(kfd_dispatcher PRIVATE /W4)
else()
    target_compile_options(kfd_dispatcher PRIVATE -Wall -Wextra -Wpedantic)
endif()
if(KFD_FREESTANDING)
    if(MSVC OR NOT CMAKE_C_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
        message(FATAL_ERROR "KFD_FREESTANDING requires a GNU-style -ffreestanding C compiler")
    endif()
    target_compile_options(kfd_dispatcher PRIVATE -ffreestanding -fno-builtin)
    target_compile_definitions(kfd_dispatcher PRIVATE KFD_REQUIRE_FREESTANDING=1)
endif()

if(KFD_BUILD_TESTS)
    enable_testing()
    add_executable(kfd_tests tests/contract.c)
    target_link_libraries(kfd_tests PRIVATE kfd_dispatcher)
    foreach(case empty order early defer owners negotiate bound fault)
        add_test(NAME kfd.${case} COMMAND kfd_tests ${case})
    endforeach()
    if(WIN32)
        add_executable(kfd_handoff tests/windows_handoff.c)
        target_link_libraries(kfd_handoff PRIVATE kfd_dispatcher)
        add_test(NAME kfd.thread_handoff COMMAND kfd_handoff)
        set_tests_properties(kfd.thread_handoff PROPERTIES TIMEOUT 20)
    endif()
endif()
