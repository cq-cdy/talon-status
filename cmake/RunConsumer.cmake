cmake_minimum_required(VERSION 3.16)
include("${CMAKE_CURRENT_LIST_DIR}/NestedBuild.cmake")
set(consumer_build "${TALON_BUILD_DIR}/consumer-${TALON_CONSUMER_MODE}")
set(consumer_args)
set(use_absl OFF)
if(TALON_CONSUMER_MODE MATCHES "^package(-absl)?$")
  set(install_prefix "${TALON_BUILD_DIR}/consumer-install-${TALON_CONSUMER_MODE}")
  talon_require_success("Install package for independent consumer"
    "${CMAKE_COMMAND}" --install "${TALON_BUILD_DIR}"
    ${talon_nested_build_args} --prefix "${install_prefix}")
  list(APPEND consumer_args "-DCMAKE_PREFIX_PATH=${install_prefix}")
  if(TALON_CONSUMER_MODE STREQUAL "package-absl")
    set(use_absl ON)
    list(APPEND consumer_args "-Dabsl_DIR=${TALON_ABSL_DIR}")
  endif()
elseif(TALON_CONSUMER_MODE MATCHES "^(subdirectory|direct)$")
  # The source integration must also work without any development files.
  set(vendor "${consumer_build}/vendor")
  file(COPY "${TALON_SOURCE_DIR}/include" DESTINATION "${vendor}")
  if(TALON_CONSUMER_MODE STREQUAL "subdirectory")
    file(COPY "${TALON_SOURCE_DIR}/CMakeLists.txt" DESTINATION "${vendor}")
  endif()
  list(APPEND consumer_args "-DTALON_STATUS_SOURCE_DIR=${vendor}")
else()
  message(FATAL_ERROR "Unknown consumer mode: ${TALON_CONSUMER_MODE}")
endif()
if(use_absl)
  list(APPEND consumer_args -DCMAKE_DISABLE_FIND_PACKAGE_absl:BOOL=FALSE)
else()
  list(APPEND consumer_args -DCMAKE_DISABLE_FIND_PACKAGE_absl:BOOL=TRUE)
endif()
talon_require_success("Configure ${TALON_CONSUMER_MODE} consumer"
  "${CMAKE_COMMAND}" -S "${TALON_SOURCE_DIR}/tests/consumer" -B "${consumer_build}"
  ${talon_nested_configure_args} ${consumer_args}
  "-DTALON_STATUS_CONSUMER_MODE=${TALON_CONSUMER_MODE}"
  "-DTALON_STATUS_CONSUMER_ABSL=${use_absl}")
talon_require_success("Build ${TALON_CONSUMER_MODE} consumer"
  "${CMAKE_COMMAND}" --build "${consumer_build}" ${talon_nested_build_args})
if(TALON_CONSUMER_MODE STREQUAL "subdirectory")
  set(stage "${consumer_build}/stage")
  talon_require_success("Install parent without vendored files"
    "${CMAKE_COMMAND}" --install "${consumer_build}"
    ${talon_nested_build_args} --prefix "${stage}")
  file(GLOB_RECURSE installed "${stage}/*")
  if(installed)
    message(FATAL_ERROR "Unexpected installation from subdirectory: ${installed}")
  endif()
endif()
set(consumer_ctest_args --output-on-failure)
if(TALON_CONFIG)
  list(APPEND consumer_ctest_args -C "${TALON_CONFIG}")
endif()
execute_process(COMMAND "${CMAKE_CTEST_COMMAND}" ${consumer_ctest_args}
  WORKING_DIRECTORY "${consumer_build}" RESULT_VARIABLE result
  OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0)
  message(FATAL_ERROR "Run ${TALON_CONSUMER_MODE} consumer failed (${result}):\n${output}\n${error}")
endif()
message(STATUS "Run ${TALON_CONSUMER_MODE} consumer: passed")
