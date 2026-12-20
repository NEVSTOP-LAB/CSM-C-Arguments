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

set(CSM_ARGUMENTS_MASSDATA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/csm_massdata")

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
  src/api_string_compound.c
  "${CSM_ARGUMENTS_MASSDATA_DIR}/csm_massdata.c")

add_library(csm_arguments SHARED ${CSM_ARGUMENTS_SOURCES})
add_library(csm_arguments::csm_arguments ALIAS csm_arguments)
target_compile_definitions(csm_arguments PRIVATE CSM_ARGUMENTS_BUILD CSM_MASSDATA_BUILD)
if(WIN32)
  # The vendored MassData core uses SRW locks and InitOnce (Vista+).
  target_compile_definitions(csm_arguments PRIVATE _WIN32_WINNT=0x0600 WINVER=0x0600)
endif()
target_include_directories(csm_arguments
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CSM_ARGUMENTS_MASSDATA_DIR})
target_link_libraries(csm_arguments PRIVATE Threads::Threads)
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
  # The vendored MassData core has an intentional function-pointer cast that
  # -Wpedantic flags; keep pedantic warnings for this repository's own sources.
  set_source_files_properties("${CSM_ARGUMENTS_MASSDATA_DIR}/csm_massdata.c"
    PROPERTIES COMPILE_OPTIONS "-Wno-pedantic")
endif()
set_target_properties(csm_arguments PROPERTIES
  OUTPUT_NAME "csm_arguments.${CSM_ARGUMENTS_ARCH_TAG}"
  VERSION ${PROJECT_VERSION}
  SOVERSION 0
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
  LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
  ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

include(GNUInstallDirs)
install(TARGETS csm_arguments
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
