cmake_minimum_required(VERSION 3.16)
project(talon-status VERSION 0.1.0 LANGUAGES CXX)

set(TALON_STATUS_CXX_STANDARD "11" CACHE STRING
    "C++ standard for Talon's own tests, examples and benchmarks")
set_property(CACHE TALON_STATUS_CXX_STANDARD PROPERTY STRINGS 11 14 17 20 23)
if(NOT TALON_STATUS_CXX_STANDARD MATCHES "^(11|14|17|20|23)$")
  message(FATAL_ERROR "TALON_STATUS_CXX_STANDARD must be 11, 14, 17, 20, or 23")
endif()
if(TALON_STATUS_CXX_STANDARD EQUAL 23 AND CMAKE_VERSION VERSION_LESS 3.20)
  message(FATAL_ERROR "C++23 configuration requires CMake 3.20 or newer")
endif()

option(TALON_STATUS_BUILD_TESTS "Build Talon's tests (no downloaded test framework)" OFF)
option(TALON_STATUS_BUILD_EXAMPLES "Build Talon's examples" OFF)
option(TALON_STATUS_BUILD_BENCHMARKS "Build the optional dependency-free microbenchmark" OFF)
option(TALON_STATUS_WITH_ABSL "Provide the optional target talon::status_absl" OFF)
option(TALON_STATUS_ABSL_TESTS "Build tests using an installed, real Abseil" OFF)

# A vendored dependency should not add files to its parent's installation.
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
  set(talon_status_install_default ON)
else()
  set(talon_status_install_default OFF)
endif()
option(TALON_STATUS_INSTALL "Install Talon headers and CMake package" ${talon_status_install_default})

if(TALON_STATUS_ABSL_TESTS AND NOT TALON_STATUS_BUILD_TESTS)
  message(FATAL_ERROR "TALON_STATUS_ABSL_TESTS requires TALON_STATUS_BUILD_TESTS=ON")
endif()

add_library(talon_status INTERFACE)
add_library(talon::status ALIAS talon_status)
set_target_properties(talon_status PROPERTIES EXPORT_NAME status)
target_include_directories(talon_status INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_features(talon_status INTERFACE cxx_std_11)
target_compile_options(talon_status INTERFACE
  $<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/Zc:preprocessor>)

if(TALON_STATUS_WITH_ABSL OR TALON_STATUS_ABSL_TESTS)
  if(NOT TARGET absl::status OR NOT TARGET absl::statusor)
    find_package(absl CONFIG REQUIRED)
  endif()
  add_library(talon_status_absl INTERFACE)
  add_library(talon::status_absl ALIAS talon_status_absl)
  target_link_libraries(talon_status_absl INTERFACE
    talon::status absl::status absl::statusor)
endif()

if(TALON_STATUS_INSTALL)
  include(GNUInstallDirs)
  include(CMakePackageConfigHelpers)
  target_include_directories(talon_status INTERFACE
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
  install(TARGETS talon_status EXPORT talon-status-targets)
  install(DIRECTORY include/talon DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
    FILES_MATCHING PATTERN "*.h")
  install(FILES LICENSE DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/talon-status")
  install(EXPORT talon-status-targets
    FILE talon-status-targets.cmake NAMESPACE talon::
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/talon-status")
  configure_package_config_file(cmake/talon-status-config.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/talon-status-config.cmake"
    INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/talon-status")
  write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/talon-status-config-version.cmake"
    VERSION "${PROJECT_VERSION}" COMPATIBILITY SameMajorVersion ARCH_INDEPENDENT)
  install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/talon-status-config.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/talon-status-config-version.cmake"
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/talon-status")
endif()

if(TALON_STATUS_BUILD_TESTS OR TALON_STATUS_BUILD_EXAMPLES OR TALON_STATUS_BUILD_BENCHMARKS)
  include(cmake/DeveloperTargets.cmake)
endif()
