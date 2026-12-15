option(TALON_STATUS_STRICT_WARNINGS "Enable strict warnings on Talon's own targets" OFF)
option(TALON_STATUS_SANITIZERS "Enable ASan and UBSan on Talon's test targets" OFF)
option(TALON_STATUS_COVERAGE "Enable GCC coverage instrumentation on test targets" OFF)

function(talon_status_project_target target)
  set_target_properties(${target} PROPERTIES
    CXX_STANDARD "${TALON_STATUS_CXX_STANDARD}"
    CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
  target_link_libraries(${target} PRIVATE talon::status)
  if(TALON_STATUS_STRICT_WARNINGS)
    if(MSVC)
      target_compile_options(${target} PRIVATE /W4 /WX /permissive-)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang|AppleClang")
      target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
  endif()
endfunction()

function(talon_status_test_target target)
  talon_status_project_target(${target})
  # Allocation fault injection replaces global new/delete in its own process.
  # Clang's static ASan runtime also defines these symbols. Keep that test
  # running with its allocator, separately from the instrumented lifetime tests.
  if(TALON_STATUS_SANITIZERS AND NOT target STREQUAL "talon_allocation_test")
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang|AppleClang" AND NOT MSVC)
      target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(${target} PRIVATE -fsanitize=address,undefined)
      if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 13)
        # Clang12 predates -fsanitize-address-use-after-return=runtime.
        target_compile_options(${target} PRIVATE -mllvm -asan-use-after-return=true)
      endif()
    else()
      message(FATAL_ERROR "TALON_STATUS_SANITIZERS currently requires GCC or Clang with ASan and UBSan")
    endif()
  endif()
  if(TALON_STATUS_COVERAGE)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
      target_compile_options(${target} PRIVATE --coverage -O0 -g)
      target_link_options(${target} PRIVATE --coverage)
    else()
      message(FATAL_ERROR "TALON_STATUS_COVERAGE currently requires GCC/gcov")
    endif()
  endif()
endfunction()

if(TALON_STATUS_BUILD_TESTS)
  enable_testing()
  find_program(TALON_STATUS_CLANG_CL NAMES clang-cl clang-cl-20 clang-cl-19
    clang-cl-18 clang-cl-17 clang-cl-16 clang-cl-15 clang-cl-14 clang-cl-13
    clang-cl-12)
  mark_as_advanced(TALON_STATUS_CLANG_CL)
  if(TALON_STATUS_CLANG_CL)
    add_test(NAME talon.clang_cl_preprocessor
      COMMAND "${TALON_STATUS_CLANG_CL}" /nologo /Zs /TP /W4 /WX
        "/I${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/preprocessor/clang_cl.cc")
  endif()
  foreach(test_name IN ITEMS status status_or macros allocation call_chain concurrency propagation forwarding)
    add_executable(talon_${test_name}_test "tests/${test_name}_test.cc")
    talon_status_test_target(talon_${test_name}_test)
    add_test(NAME "talon.${test_name}" COMMAND talon_${test_name}_test)
  endforeach()
  # Exercise a real no-exceptions consumer independently of the host flags.
  # No compile option or standard library setting escapes this executable.
  if(MSVC OR CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_executable(talon_no_exceptions_test tests/no_exceptions_test.cc)
    talon_status_test_target(talon_no_exceptions_test)
    if(MSVC)
      target_compile_options(talon_no_exceptions_test PRIVATE /EHs-c-)
      target_compile_definitions(talon_no_exceptions_test PRIVATE _HAS_EXCEPTIONS=0)
    else()
      target_compile_options(talon_no_exceptions_test PRIVATE -fno-exceptions)
    endif()
    add_test(NAME talon.no_exceptions COMMAND talon_no_exceptions_test)
    foreach(misuse IN ITEMS construct_ok assign_ok replace_error value deref arrow)
      add_test(NAME talon.no_exceptions.${misuse}
        COMMAND talon_no_exceptions_test "${misuse}")
    endforeach()
  endif()

  # libstdc++ uses dynamic_cast when installing a custom numpunct facet.
  # Keep RTTI local to the fixture, even when testing Talon with -fno-rtti.
  target_sources(talon_status_test PRIVATE tests/grouped_locale.cc)
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" AND NOT MSVC)
    set_property(SOURCE tests/grouped_locale.cc APPEND PROPERTY COMPILE_OPTIONS -frtti)
  endif()

  find_package(Threads REQUIRED)
  target_link_libraries(talon_concurrency_test PRIVATE Threads::Threads)
  set_tests_properties(talon.concurrency PROPERTIES TIMEOUT 60)

  add_executable(talon_macros_line_test tests/macros_test.cc)
  talon_status_test_target(talon_macros_line_test)
  target_compile_definitions(talon_macros_line_test PRIVATE TALON_STATUS_USE_LINE_COUNTER=1)
  add_test(NAME talon.macros_line COMMAND talon_macros_line_test)
  add_executable(talon_call_chain_line_test tests/call_chain_test.cc)
  talon_status_test_target(talon_call_chain_line_test)
  target_compile_definitions(talon_call_chain_line_test PRIVATE TALON_STATUS_USE_LINE_COUNTER=1)
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" AND NOT MSVC)
    target_compile_options(talon_call_chain_line_test PRIVATE -fno-elide-constructors)
  endif()
  add_test(NAME talon.call_chain_line COMMAND talon_call_chain_line_test)

  add_library(talon_header_tests OBJECT
    tests/headers/config.cc tests/headers/status_fwd.cc
    tests/headers/status.cc tests/headers/status_or.cc
    tests/headers/status_macros.cc tests/headers/status_macros_short.cc)
  talon_status_test_target(talon_header_tests)
  add_executable(talon_multitu_test tests/headers/link_main.cc
    tests/headers/link_a.cc tests/headers/link_b.cc)
  talon_status_test_target(talon_multitu_test)
  add_test(NAME talon.multitu COMMAND talon_multitu_test)

  if(TALON_STATUS_ABSL_TESTS)
    add_executable(talon_absl_test tests/absl_test.cc)
    talon_status_test_target(talon_absl_test)
    target_link_libraries(talon_absl_test PRIVATE talon::status_absl)
    add_test(NAME talon.absl COMMAND talon_absl_test)
    add_executable(talon_absl_chain_test tests/absl_chain_test.cc)
    talon_status_test_target(talon_absl_chain_test)
    target_link_libraries(talon_absl_chain_test PRIVATE talon::status_absl)
    add_test(NAME talon.absl_chain COMMAND talon_absl_chain_test)
    add_library(talon_absl_header_test OBJECT tests/headers/absl_adapter.cc)
    talon_status_test_target(talon_absl_header_test)
    target_link_libraries(talon_absl_header_test PRIVATE talon::status_absl)
  endif()

  # Every nested build uses the same compiler, generator and relevant platform flags.
  set(talon_status_nested_args
    "-DTALON_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
    "-DTALON_BUILD_DIR=${CMAKE_CURRENT_BINARY_DIR}"
    "-DTALON_GENERATOR=${CMAKE_GENERATOR}"
    "-DTALON_GENERATOR_PLATFORM=${CMAKE_GENERATOR_PLATFORM}"
    "-DTALON_GENERATOR_TOOLSET=${CMAKE_GENERATOR_TOOLSET}"
    "-DTALON_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}"
    "-DTALON_CXX_COMPILER=${CMAKE_CXX_COMPILER}"
    "-DTALON_CXX_FLAGS=${CMAKE_CXX_FLAGS}"
    "-DTALON_CXX_FLAGS_DEBUG=${CMAKE_CXX_FLAGS_DEBUG}"
    "-DTALON_CXX_FLAGS_RELEASE=${CMAKE_CXX_FLAGS_RELEASE}"
    "-DTALON_CXX_FLAGS_RELWITHDEBINFO=${CMAKE_CXX_FLAGS_RELWITHDEBINFO}"
    "-DTALON_CXX_FLAGS_MINSIZEREL=${CMAKE_CXX_FLAGS_MINSIZEREL}"
    "-DTALON_TOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE}"
    "-DTALON_OSX_SYSROOT=${CMAKE_OSX_SYSROOT}"
    "-DTALON_OSX_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET}"
    "-DTALON_SYSROOT=${CMAKE_SYSROOT}"
    "-DTALON_MSVC_RUNTIME_LIBRARY=${CMAKE_MSVC_RUNTIME_LIBRARY}"
    "-DTALON_CXX_STANDARD=${TALON_STATUS_CXX_STANDARD}"
    "-DTALON_ABSL_DIR=${absl_DIR}"
    "-DTALON_CONFIG=$<CONFIG>")
  # A universal build has a semicolon-separated list. Passing it through
  # the nested CTest command lists silently drops all but the first arch.
  if(CMAKE_OSX_ARCHITECTURES)
    set(talon_arch_cache "${CMAKE_CURRENT_BINARY_DIR}/talon-architectures.cmake")
    file(GENERATE OUTPUT "${talon_arch_cache}" CONTENT
      "set(CMAKE_OSX_ARCHITECTURES [==[${CMAKE_OSX_ARCHITECTURES}]==] CACHE STRING \"Talon test architectures\" FORCE)\n")
    list(APPEND talon_status_nested_args "-DTALON_ARCH_CACHE=${talon_arch_cache}")
  endif()
  file(GLOB talon_status_compile_fail_sources CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/compile_fail/*.cc")
  foreach(source IN LISTS talon_status_compile_fail_sources)
    get_filename_component(test_name "${source}" NAME_WE)
    add_test(NAME "talon.compile_fail.${test_name}"
      COMMAND "${CMAKE_COMMAND}" ${talon_status_nested_args}
        "-DTALON_TEST_SOURCE=${source}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/RunCompileFail.cmake")
  endforeach()
  foreach(case IN ITEMS invalid_standard absl_tests_without_core_tests)
    add_test(NAME "talon.configure_fail.${case}"
      COMMAND "${CMAKE_COMMAND}" ${talon_status_nested_args}
        "-DTALON_CONFIGURE_CASE=${case}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/RunConfigureFail.cmake")
  endforeach()
  set(talon_consumer_modes subdirectory direct)
  if(TALON_STATUS_INSTALL)
    list(APPEND talon_consumer_modes package)
    if(TALON_STATUS_ABSL_TESTS)
      list(APPEND talon_consumer_modes package-absl)
    endif()
  endif()
  foreach(mode IN LISTS talon_consumer_modes)
    add_test(NAME "talon.consumer.${mode}"
      COMMAND "${CMAKE_COMMAND}" ${talon_status_nested_args}
        "-DTALON_CONSUMER_MODE=${mode}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/RunConsumer.cmake")
    if(mode MATCHES "^package")
      # Both installs write the same install_manifest.txt in the build tree.
      set_tests_properties("talon.consumer.${mode}" PROPERTIES RESOURCE_LOCK talon_install)
    endif()
  endforeach()
endif()

if(TALON_STATUS_BUILD_EXAMPLES)
  add_executable(talon_status_example examples/basic.cc)
  talon_status_project_target(talon_status_example)
  if(TALON_STATUS_BUILD_TESTS)
    add_test(NAME talon.example COMMAND talon_status_example)
  endif()
endif()

if(TALON_STATUS_BUILD_BENCHMARKS)
  add_executable(talon_status_benchmark benchmarks/status_benchmark.cc benchmarks/workloads.cc)
  talon_status_project_target(talon_status_benchmark)
  if(TALON_STATUS_BUILD_TESTS)
    add_test(NAME talon.benchmark_smoke COMMAND talon_status_benchmark 128 1)
  endif()
endif()
