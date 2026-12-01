cmake_minimum_required(VERSION 3.14)

# Single source of truth for the version: include/hotsmap/config.hpp
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/include/hotsmap/config.hpp" HOTSMAP_CONFIG_TEXT)
string(REGEX MATCH "define[ ]+HOTSMAP_VERSION_STRING[ ]+\"([0-9]+\\.[0-9]+\\.[0-9]+)\"" _ "${HOTSMAP_CONFIG_TEXT}")
if(NOT CMAKE_MATCH_1)
  message(FATAL_ERROR "hotsmap: cannot read HOTSMAP_VERSION_STRING from config.hpp")
endif()

project(hotsmap VERSION ${CMAKE_MATCH_1} LANGUAGES CXX)

# Header-only library (C++98 is enough, no compile feature is required).
add_library(hotsmap INTERFACE)
add_library(hotsmap::hotsmap ALIAS hotsmap)
target_include_directories(hotsmap INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  set(HOTSMAP_IS_TOP_LEVEL ON)
else()
  set(HOTSMAP_IS_TOP_LEVEL OFF)
endif()

option(HOTSMAP_BUILD_TESTS "Build the hotsmap tests" ${HOTSMAP_IS_TOP_LEVEL})
option(HOTSMAP_BUILD_EXAMPLES "Build the hotsmap examples" ${HOTSMAP_IS_TOP_LEVEL})
option(HOTSMAP_INSTALL "Install hotsmap" ${HOTSMAP_IS_TOP_LEVEL})

function(hotsmap_set_warnings target)
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(${target} PRIVATE -Wall -Wextra -Werror -pedantic -Wshadow -Wconversion)
  endif()
endfunction()

if(HOTSMAP_BUILD_TESTS)
  enable_testing()
  file(GLOB HOTSMAP_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp")

  add_executable(hotsmap_tests ${HOTSMAP_TEST_SOURCES})
  target_link_libraries(hotsmap_tests PRIVATE hotsmap::hotsmap)
  target_include_directories(hotsmap_tests PRIVATE tests)
  hotsmap_set_warnings(hotsmap_tests)
  add_test(NAME hotsmap_tests COMMAND hotsmap_tests)

  # Same tests against the amalgamated single header.
  add_executable(hotsmap_tests_single ${HOTSMAP_TEST_SOURCES})
  target_include_directories(hotsmap_tests_single PRIVATE tests single_include)
  target_compile_definitions(hotsmap_tests_single PRIVATE HOTSMAP_TEST_SINGLE_HEADER)
  hotsmap_set_warnings(hotsmap_tests_single)
  add_test(NAME hotsmap_tests_single COMMAND hotsmap_tests_single)

  find_package(Python3 COMPONENTS Interpreter)
  if(Python3_FOUND)
    add_test(NAME hotsmap_single_header_is_up_to_date
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/amalgamate.py --check)
  endif()
endif()

if(HOTSMAP_BUILD_EXAMPLES)
  foreach(example basic custom_keys)
    add_executable(example_${example} examples/${example}.cpp)
    target_link_libraries(example_${example} PRIVATE hotsmap::hotsmap)
    hotsmap_set_warnings(example_${example})
  endforeach()
endif()

if(HOTSMAP_INSTALL)
  include(GNUInstallDirs)
  include(CMakePackageConfigHelpers)

  install(DIRECTORY include/hotsmap DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
  install(FILES single_include/hotsmap.hpp DESTINATION ${CMAKE_INSTALL_DATADIR}/hotsmap)
  install(TARGETS hotsmap EXPORT hotsmapTargets)
  install(EXPORT hotsmapTargets NAMESPACE hotsmap:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/hotsmap)

  configure_package_config_file(cmake/hotsmapConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/hotsmapConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/hotsmap)
  write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/hotsmapConfigVersion.cmake"
    VERSION ${PROJECT_VERSION} COMPATIBILITY SameMajorVersion ARCH_INDEPENDENT)
  install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/hotsmapConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/hotsmapConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/hotsmap)
endif()
