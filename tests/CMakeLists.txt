set(CSM_ARGUMENTS_TEST_TARGETS
  test_core_text
  test_mass_data
  test_variant
  test_hexstr
  test_api_string
  test_interop_samples
  test_poc_samples
  test_type_coverage
  test_robustness
  test_thread_safety)

if(UNIX AND CMAKE_C_COMPILER MATCHES "(^|/)zig-cc\\.sh$")
  set(CMAKE_SHARED_LIBRARY_RPATH_LINK_C_FLAG "")
endif()

foreach(test_target IN LISTS CSM_ARGUMENTS_TEST_TARGETS)
  add_executable(${test_target} ${test_target}.c)
  target_link_libraries(${test_target} PRIVATE csm_arguments)
  target_include_directories(${test_target} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/src)
  if(NOT WIN32)
    target_link_libraries(${test_target} PRIVATE csm_massdata m Threads::Threads)
  endif()
  if(MSVC)
    target_compile_options(${test_target} PRIVATE /W4)
  else()
    target_compile_options(${test_target} PRIVATE -Wall -Wextra)
  endif()
  set_target_properties(${test_target} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
  add_test(NAME ${test_target} COMMAND $<TARGET_FILE:${test_target}>)
  set_tests_properties(${test_target} PROPERTIES LABELS "unit" TIMEOUT 300)
endforeach()

set_tests_properties(test_interop_samples test_poc_samples test_type_coverage PROPERTIES LABELS "interop")
set_tests_properties(test_robustness PROPERTIES LABELS "robustness")
set_tests_properties(test_mass_data PROPERTIES LABELS "massdata")
set_tests_properties(test_thread_safety PROPERTIES LABELS "unit;thread")
