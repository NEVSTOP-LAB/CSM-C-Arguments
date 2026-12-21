cmake_minimum_required(VERSION 3.16)
project(csm_arguments VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  add_compile_options(/utf-8)
endif()

include(CTest)
find_package(Threads REQUIRED)

if(CMAKE_SIZEOF_VOID_P EQUAL 4)
  set(CSM_ARGUMENTS_ARCH_TAG x86)
else()
  string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" CSM_ARGUMENTS_PROCESSOR_LOWER)
  if(CSM_ARGUMENTS_PROCESSOR_LOWER MATCHES "^(aarch64|arm64|arm64e)$")
    set(CSM_ARGUMENTS_ARCH_TAG arm64)
  else()
    set(CSM_ARGUMENTS_ARCH_TAG x64)
  endif()
endif()

set(CSM_ARGUMENTS_MASSDATA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/csm_massdata"
  CACHE PATH "MassData binary distribution directory")
if(WIN32)
  if(CSM_ARGUMENTS_ARCH_TAG STREQUAL "x86")
    set(CSM_ARGUMENTS_MASSDATA_PLATFORM win32)
  elseif(CSM_ARGUMENTS_ARCH_TAG STREQUAL "x64")
    set(CSM_ARGUMENTS_MASSDATA_PLATFORM win64)
  else()
    message(FATAL_ERROR "Unsupported MassData architecture: ${CSM_ARGUMENTS_ARCH_TAG}")
  endif()
  set(CSM_ARGUMENTS_MASSDATA_NAME "csm_massdata.${CSM_ARGUMENTS_ARCH_TAG}")
  set(CSM_ARGUMENTS_MASSDATA_RUNTIME "${CSM_ARGUMENTS_MASSDATA_DIR}/${CSM_ARGUMENTS_MASSDATA_PLATFORM}/${CSM_ARGUMENTS_MASSDATA_NAME}.dll")
  set(CSM_ARGUMENTS_MASSDATA_LINK "${CSM_ARGUMENTS_MASSDATA_DIR}/${CSM_ARGUMENTS_MASSDATA_PLATFORM}/${CSM_ARGUMENTS_MASSDATA_NAME}.lib")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  if(CSM_ARGUMENTS_ARCH_TAG STREQUAL "arm64")
    set(CSM_ARGUMENTS_MASSDATA_PLATFORM linux-arm64)
  elseif(CSM_ARGUMENTS_ARCH_TAG STREQUAL "x64")
    set(CSM_ARGUMENTS_MASSDATA_PLATFORM linux64)
  else()
    message(FATAL_ERROR "Unsupported MassData architecture: ${CSM_ARGUMENTS_ARCH_TAG}")
  endif()
  set(CSM_ARGUMENTS_MASSDATA_RUNTIME "${CSM_ARGUMENTS_MASSDATA_DIR}/${CSM_ARGUMENTS_MASSDATA_PLATFORM}/libcsm_massdata.${CSM_ARGUMENTS_ARCH_TAG}.so.1")
  set(CSM_ARGUMENTS_MASSDATA_LINK "${CSM_ARGUMENTS_MASSDATA_RUNTIME}")
else()
  message(FATAL_ERROR "Unsupported MassData platform: ${CMAKE_SYSTEM_NAME}")
endif()

add_library(csm_massdata SHARED IMPORTED)
set_target_properties(csm_massdata PROPERTIES IMPORTED_LOCATION "${CSM_ARGUMENTS_MASSDATA_RUNTIME}")
if(WIN32)
  set_target_properties(csm_massdata PROPERTIES IMPORTED_IMPLIB "${CSM_ARGUMENTS_MASSDATA_LINK}")
endif()

set(CSM_ARGUMENTS_SOURCES
  src/internal.c
  src/type.c
  src/value.c
  src/protocol.c
  src/safe_str.c
  src/error_str.c
  src/mass_data.c
  src/variant_td.c
  src/variant_data.c
  src/variant_blob.c
  src/hex_str.c
  src/api_string.c
  src/api_string_compound.c)

add_library(csm_arguments SHARED ${CSM_ARGUMENTS_SOURCES})
add_library(csm_arguments::csm_arguments ALIAS csm_arguments)
target_compile_definitions(csm_arguments PRIVATE CSM_ARGUMENTS_BUILD)
target_include_directories(csm_arguments
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CSM_ARGUMENTS_MASSDATA_DIR}/include)
target_link_libraries(csm_arguments PRIVATE Threads::Threads csm_massdata)
set(CSM_ARGUMENTS_RUNTIME_DIR "${CMAKE_BINARY_DIR}/bin")
if(CMAKE_CONFIGURATION_TYPES)
  string(APPEND CSM_ARGUMENTS_RUNTIME_DIR "/$<CONFIG>")
endif()
add_custom_target(csm_massdata_runtime
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${CSM_ARGUMENTS_RUNTIME_DIR}"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different
    "${CSM_ARGUMENTS_MASSDATA_RUNTIME}" "${CSM_ARGUMENTS_RUNTIME_DIR}")
add_custom_target(csm_massdata_package
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_SOURCE_DIR}/lib"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different
    "${CSM_ARGUMENTS_MASSDATA_RUNTIME}" "${CMAKE_CURRENT_SOURCE_DIR}/lib")
add_dependencies(csm_arguments csm_massdata_runtime csm_massdata_package)
add_custom_command(TARGET csm_arguments POST_BUILD
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different
    "$<TARGET_FILE:csm_arguments>" "${CMAKE_CURRENT_SOURCE_DIR}/lib"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different
    "$<TARGET_LINKER_FILE:csm_arguments>" "${CMAKE_CURRENT_SOURCE_DIR}/lib")
if(NOT WIN32)
  target_link_libraries(csm_arguments PRIVATE m)
  target_link_options(csm_arguments PRIVATE -Wl,-z,nodelete)
  set_target_properties(csm_arguments PROPERTIES C_VISIBILITY_PRESET hidden)
elseif(MINGW)
  target_link_options(csm_arguments PRIVATE
    -static-libgcc
    -Wl,--major-subsystem-version,6,--minor-subsystem-version,0
    -Wl,--major-os-version,6,--minor-os-version,0)
endif()
if(MSVC)
  target_compile_options(csm_arguments PRIVATE /W4)
else()
  target_compile_options(csm_arguments PRIVATE -Wall -Wextra -Wpedantic)
endif()
set_target_properties(csm_arguments PROPERTIES
  OUTPUT_NAME "csm_arguments.${CSM_ARGUMENTS_ARCH_TAG}"
  VERSION ${PROJECT_VERSION}
  SOVERSION 0
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
  LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
  ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
if(NOT WIN32)
  set_target_properties(csm_arguments PROPERTIES BUILD_RPATH "$ORIGIN" INSTALL_RPATH "$ORIGIN")
endif()

include(GNUInstallDirs)
install(TARGETS csm_arguments
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
if(WIN32)
  install(FILES "${CSM_ARGUMENTS_MASSDATA_RUNTIME}" DESTINATION ${CMAKE_INSTALL_BINDIR})
else()
  install(FILES "${CSM_ARGUMENTS_MASSDATA_RUNTIME}" DESTINATION ${CMAKE_INSTALL_LIBDIR})
endif()

if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
