cmake_minimum_required(VERSION 3.16)
project(ministar CXX)

set(CMAKE_CXX_STANDARD 20)
option(MINISTAR_MODULE "Also build the experimental C++20 module interface" OFF)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(MINISTAR_SANITIZE "Build with AddressSanitizer and UBSan" OFF)

find_package(Threads REQUIRED)

file(GLOB_RECURSE MINISTAR_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/*.cc)
add_library(ministar ${MINISTAR_SOURCES})
target_include_directories(ministar PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(ministar PUBLIC Threads::Threads)
target_compile_options(ministar PRIVATE -Wall -Wextra)

if(MINISTAR_SANITIZE)
    target_compile_options(ministar PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(ministar PUBLIC -fsanitize=address,undefined)
endif()

if(MINISTAR_MODULE)
    add_library(ministar_module)
    target_sources(ministar_module PUBLIC FILE_SET CXX_MODULES FILES ${CMAKE_SOURCE_DIR}/src/ministar.cppm)
    target_link_libraries(ministar_module PUBLIC ministar)
endif()

enable_testing()

file(GLOB MINISTAR_TESTS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/unit/*_test.cc)
foreach(test_src ${MINISTAR_TESTS})
    get_filename_component(test_name ${test_src} NAME_WE)
    add_executable(${test_name} ${test_src})
    target_link_libraries(${test_name} PRIVATE ministar)
    target_include_directories(${test_name} PRIVATE ${CMAKE_SOURCE_DIR}/tests/unit)
    # Tests that talk across shards run with two of them.
    if(test_name MATCHES "smp|socket|memory")
        add_test(NAME ${test_name} COMMAND ${test_name} --smp 2)
    else()
        add_test(NAME ${test_name} COMMAND ${test_name})
    endif()
    set_tests_properties(${test_name} PROPERTIES TIMEOUT 60)
endforeach()

file(GLOB MINISTAR_APPS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/apps/*.cc)
foreach(app_src ${MINISTAR_APPS})
    get_filename_component(app_name ${app_src} NAME_WE)
    add_executable(${app_name} ${app_src})
    target_link_libraries(${app_name} PRIVATE ministar)
endforeach()
