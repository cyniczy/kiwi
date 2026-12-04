# Kiwi - a CEF-based web browser.
#
# The CEF binary distribution is referenced read-only via CEF_ROOT and never
# modified.
#
# Windows (from C:\Projects\MyBrowser):
#   cmake -S src -B out -G "Visual Studio 17 2022" -A x64
#   cmake --build out --config Release --target Kiwi
#   -> out\Release\Kiwi.exe
#
# macOS, Apple Silicon (from the project folder; see tools/mac/build_mac.sh,
# which also downloads CEF and packages a .dmg):
#   cmake -S src -B out-mac -G Ninja -DCMAKE_BUILD_TYPE=Release -DPROJECT_ARCH=arm64
#   cmake --build out-mac --target Kiwi
#   -> out-mac/Release/Kiwi.app
#
# Branding assets live in src/branding/ and are generated from the original
# logo by tools/make_kiwi_icons.ps1.

cmake_minimum_required(VERSION 3.21)

set(CMAKE_CONFIGURATION_TYPES Debug Release CACHE STRING
    "Supported configurations" FORCE)

# Single-configuration generators (Ninja, Makefiles) default to Release.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_GENERATOR MATCHES "Visual Studio|Xcode")
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build configuration" FORCE)
endif()

project(Kiwi LANGUAGES C CXX)

set_property(GLOBAL PROPERTY USE_FOLDERS ON)

# Kiwi's version, taken from resource.h so there is one place to change it.
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/resource.h" _kiwi_version_line
     REGEX "^#define KIWI_VERSION_STR ")
string(REGEX MATCH "\"([0-9]+)\\.([0-9]+)\\.([0-9]+)" _kiwi_version_match
       "${_kiwi_version_line}")
set(KIWI_VERSION "${CMAKE_MATCH_1}.${CMAKE_MATCH_2}.${CMAKE_MATCH_3}")


#
# Locate the CEF binary distribution (read-only).
# Override with -DCEF_ROOT=<path> to use a different CEF version.
#

set(KIWI_CEF_VERSION "158.0.7+g8900448+chromium-158.0.8127.108")
if(APPLE)
  # Native Apple Silicon by default. PROJECT_ARCH is read by CEF's cmake
  # files to set CMAKE_OSX_ARCHITECTURES.
  if(NOT DEFINED PROJECT_ARCH)
    set(PROJECT_ARCH "arm64")
  endif()
  if(PROJECT_ARCH STREQUAL "arm64")
    set(_kiwi_cef_platform "macosarm64")
  elseif(PROJECT_ARCH STREQUAL "x86_64")
    set(_kiwi_cef_platform "macosx64")
  else()
    message(FATAL_ERROR "Unsupported macOS PROJECT_ARCH=${PROJECT_ARCH}")
  endif()
else()
  set(_kiwi_cef_platform "windows64")
endif()

set(CEF_ROOT
    "${CMAKE_CURRENT_SOURCE_DIR}/../cef_binary_${KIWI_CEF_VERSION}_${_kiwi_cef_platform}"
    CACHE PATH "Path to the CEF binary distribution")
get_filename_component(CEF_ROOT "${CEF_ROOT}" ABSOLUTE)
if(NOT EXISTS "${CEF_ROOT}/cmake/FindCEF.cmake")
  message(FATAL_ERROR "CEF distribution not found at CEF_ROOT=${CEF_ROOT}")
endif()
set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CEF_ROOT}/cmake")

find_package(CEF REQUIRED)

if(OS_MAC AND NOT CMAKE_OSX_ARCHITECTURES STREQUAL PROJECT_ARCH)
  message(FATAL_ERROR
    "CMAKE_OSX_ARCHITECTURES=${CMAKE_OSX_ARCHITECTURES} does not match "
    "PROJECT_ARCH=${PROJECT_ARCH}")
endif()

if(MSVC)
  # Release binaries must not carry build-machine paths: trim the source path
  # prefix from __FILE__ (used by CEF's wrapper logging) - applies to the
  # wrapper library added below too - and embed only the PDB's file name.
  get_filename_component(KIWI_PROJECT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
  file(TO_NATIVE_PATH "${KIWI_PROJECT_ROOT}/" KIWI_PROJECT_ROOT_NATIVE)
  add_compile_options("$<$<CONFIG:Release>:/d1trimfile:${KIWI_PROJECT_ROOT_NATIVE}>")
  add_link_options("$<$<CONFIG:Release>:/PDBALTPATH:%_PDB%>")
elseif(OS_MAC)
  # Same for clang: no build-machine paths in __FILE__ or debug info.
  get_filename_component(KIWI_PROJECT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
  add_compile_options("-ffile-prefix-map=${KIWI_PROJECT_ROOT}/=")
endif()

# Build the libcef_dll_wrapper static library from the distribution's sources.
# Its build output goes into our own build directory, not into CEF_ROOT.
add_subdirectory(${CEF_LIBCEF_DLL_WRAPPER_PATH} libcef_dll_wrapper)


#
# Sources.
#

# Shared by Windows and macOS.
set(KIWI_SRCS
  app.cc
  app.h
  browser_window.cc
  browser_window.h
  platform.h
  settings.cc
  settings.h
  )
if(OS_WINDOWS)
  list(APPEND KIWI_SRCS main_win.cc platform_win.cc resource.h)
elseif(OS_MAC)
  list(APPEND KIWI_SRCS main_mac.mm platform_mac.mm)
endif()
source_group(Kiwi FILES ${KIWI_SRCS})

# macOS helper apps (renderer, GPU, ...). They reuse Kiwi's App class, which
# carries the renderer-side handlers, and with it the shared code it refers
# to (unused parts are dead-stripped at link time).
set(KIWI_HELPER_SRCS
  app.cc
  app.h
  browser_window.cc
  browser_window.h
  platform.h
  platform_mac.mm
  process_helper_mac.cc
  settings.cc
  settings.h
  )

# HTML/CSS/JS for the tab strip and address bar.
set(KIWI_UI_SRCS
  ui/index.html
  ui/style.css
  ui/platform-mac.css
  ui/app.js
  )
source_group(Kiwi\\\\ui FILES ${KIWI_UI_SRCS})

set(KIWI_BRANDING_DIR "${CMAKE_CURRENT_SOURCE_DIR}/branding")


#
# macOS: Kiwi.app with its five helper apps.
#

if(OS_MAC)
  # Objective-C ARC (main_mac.mm, platform_mac.mm).
  list(APPEND CEF_COMPILER_FLAGS -fobjc-arc)

  set(KIWI_BUNDLE_ID "local.kiwi.browser" CACHE STRING
      "macOS bundle identifier (use your own reverse-DNS id when signing)")

  set(CEF_TARGET "Kiwi")
  set(CEF_HELPER_TARGET "Kiwi_Helper")
  set(CEF_HELPER_OUTPUT_NAME "Kiwi Helper")
  SET_CEF_TARGET_OUT_DIR()
  set(CEF_APP "${CEF_TARGET_OUT_DIR}/${CEF_TARGET}.app")

  # Variables substituted into mac/Info.plist.in.
  set(EXECUTABLE_NAME "${CEF_TARGET}")
  set(PRODUCT_NAME "${CEF_TARGET}")

  set(KIWI_MAC_RESOURCES "${KIWI_BRANDING_DIR}/kiwi.icns")

  add_executable(${CEF_TARGET} MACOSX_BUNDLE ${KIWI_SRCS})
  SET_EXECUTABLE_TARGET_PROPERTIES(${CEF_TARGET})
  target_include_directories(${CEF_TARGET} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  add_dependencies(${CEF_TARGET} libcef_dll_wrapper)
  # The CEF framework is not linked: it is loaded at runtime
  # (CefScopedLibraryLoader), as the macOS sandbox requires.
  target_link_libraries(${CEF_TARGET} libcef_dll_wrapper ${CEF_STANDARD_LIBS})
  set_target_properties(${CEF_TARGET} PROPERTIES
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/mac/Info.plist.in")

  # Kiwi.app/Contents/Frameworks/Chromium Embedded Framework.framework
  COPY_MAC_FRAMEWORK("${CEF_TARGET}" "${CEF_BINARY_DIR}" "${CEF_APP}")

  foreach(_suffix_list ${CEF_HELPER_APP_SUFFIXES})
    string(REPLACE ":" ";" _suffix_list ${_suffix_list})
    list(GET _suffix_list 0 _name_suffix)
    list(GET _suffix_list 1 _target_suffix)
    list(GET _suffix_list 2 _plist_suffix)

    set(_helper_target "${CEF_HELPER_TARGET}${_target_suffix}")
    set(_helper_output_name "${CEF_HELPER_OUTPUT_NAME}${_name_suffix}")

    # One Info.plist per helper (configure_file would share variables).
    set(_helper_info_plist "${CMAKE_CURRENT_BINARY_DIR}/helper-Info${_target_suffix}.plist")
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/mac/helper-Info.plist.in" _plist_contents)
    string(REPLACE "\${EXECUTABLE_NAME}" "${_helper_output_name}" _plist_contents "${_plist_contents}")
    string(REPLACE "\${PRODUCT_NAME}" "${_helper_output_name}" _plist_contents "${_plist_contents}")
    string(REPLACE "\${BUNDLE_ID_SUFFIX}" "${_plist_suffix}" _plist_contents "${_plist_contents}")
    string(REPLACE "\${KIWI_BUNDLE_ID}" "${KIWI_BUNDLE_ID}" _plist_contents "${_plist_contents}")
    string(REPLACE "\${KIWI_VERSION}" "${KIWI_VERSION}" _plist_contents "${_plist_contents}")
    file(WRITE ${_helper_info_plist} "${_plist_contents}")

    add_executable(${_helper_target} MACOSX_BUNDLE ${KIWI_HELPER_SRCS})
    SET_EXECUTABLE_TARGET_PROPERTIES(${_helper_target})
    target_include_directories(${_helper_target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    add_dependencies(${_helper_target} libcef_dll_wrapper)
    target_link_libraries(${_helper_target} libcef_dll_wrapper ${CEF_STANDARD_LIBS})
    set_target_properties(${_helper_target} PROPERTIES
      MACOSX_BUNDLE_INFO_PLIST ${_helper_info_plist}
      OUTPUT_NAME ${_helper_output_name}
      FOLDER helpers)

    add_dependencies(${CEF_TARGET} "${_helper_target}")
    add_custom_command(
      TARGET ${CEF_TARGET}
      POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_directory
              "${CEF_TARGET_OUT_DIR}/${_helper_output_name}.app"
              "${CEF_APP}/Contents/Frameworks/${_helper_output_name}.app"
      VERBATIM)
  endforeach()

  # Kiwi.app/Contents/Resources/kiwi.icns
  COPY_MAC_RESOURCES("${KIWI_MAC_RESOURCES}" "branding/" "${CEF_TARGET}"
                     "${CMAKE_CURRENT_SOURCE_DIR}" "${CEF_APP}")

  # Kiwi.app/Contents/Resources/ui: copied whenever Kiwi links, and on every
  # full build (so UI-only edits need no relink).
  add_custom_command(
    TARGET ${CEF_TARGET}
    POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/ui" "${CEF_APP}/Contents/Resources/ui"
    VERBATIM)
  add_custom_target(${CEF_TARGET}_ui ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/ui" "${CEF_APP}/Contents/Resources/ui"
    SOURCES ${KIWI_UI_SRCS}
    COMMENT "Copying Kiwi UI files"
    VERBATIM)
  add_dependencies(${CEF_TARGET}_ui ${CEF_TARGET})

  PRINT_CEF_CONFIG()
  return()
endif()


#
# Windows.
#

set(KIWI_WIN_SRCS
  win/kiwi.rc
  win/kiwi_version.rc
  )
source_group(Kiwi\\\\win FILES ${KIWI_WIN_SRCS})
set_source_files_properties(win/kiwi_version.rc PROPERTIES HEADER_FILE_ONLY TRUE)


#
# kiwi_brand_exe: build tool that writes Kiwi's icon and version info into
# Kiwi.exe (a copy of CEF's bootstrap.exe launcher).
#

add_executable(kiwi_brand_exe tools/brand_exe.cc win/kiwi_exe.rc)
target_include_directories(kiwi_brand_exe PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/win ${KIWI_BRANDING_DIR})
target_compile_definitions(kiwi_brand_exe PRIVATE UNICODE _UNICODE)
# Keep the build tool out of the app's output folder.
set_target_properties(kiwi_brand_exe PROPERTIES
  FOLDER tools
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools")


#
# Kiwi target (Windows).
#

set(CEF_TARGET "Kiwi")

# Logical target used to link libcef.lib.
ADD_LOGICAL_TARGET("libcef_lib" "${CEF_LIB_DEBUG}" "${CEF_LIB_RELEASE}")

# Output goes to <build dir>/<Config> (e.g. out/Release).
SET_CEF_TARGET_OUT_DIR()

if(USE_SANDBOX)
  # With the sandbox (the default), the app is Kiwi.dll, loaded by CEF's
  # bootstrap.exe launcher, which is copied next to it as Kiwi.exe...
  add_library(${CEF_TARGET} SHARED ${KIWI_SRCS} ${KIWI_WIN_SRCS})
  SET_LIBRARY_TARGET_PROPERTIES(${CEF_TARGET})

  COPY_SINGLE_FILE(${CEF_TARGET} ${CEF_BINARY_DIR}/bootstrap.exe
                   ${CEF_TARGET_OUT_DIR}/${CEF_TARGET}.exe)

  # ...and then branded with Kiwi's icon and version info.
  add_dependencies(${CEF_TARGET} kiwi_brand_exe)
  add_custom_command(
    TARGET ${CEF_TARGET}
    POST_BUILD
    COMMAND $<TARGET_FILE:kiwi_brand_exe> "${CEF_TARGET_OUT_DIR}/${CEF_TARGET}.exe"
    COMMENT "Branding ${CEF_TARGET}.exe"
    VERBATIM)

  if(CMAKE_GENERATOR MATCHES "Visual Studio")
    set_target_properties(${CEF_TARGET} PROPERTIES
      VS_DEBUGGER_COMMAND "$<TARGET_FILE_DIR:${CEF_TARGET}>/${CEF_TARGET}.exe")
    set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT ${CEF_TARGET})
  endif()
else()
  # Without the sandbox, build a normal executable (resources compile in).
  add_executable(${CEF_TARGET} WIN32 ${KIWI_SRCS} ${KIWI_WIN_SRCS})
  SET_EXECUTABLE_TARGET_PROPERTIES(${CEF_TARGET})
  ADD_WINDOWS_MANIFEST("${CMAKE_CURRENT_SOURCE_DIR}/win" "${CEF_TARGET}" "exe")
endif()

# src/ for our headers; win/ and branding/ for the resource compiler.
target_include_directories(${CEF_TARGET} PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/win ${KIWI_BRANDING_DIR})

add_dependencies(${CEF_TARGET} libcef_dll_wrapper)
target_link_libraries(${CEF_TARGET} libcef_lib libcef_dll_wrapper ${CEF_STANDARD_LIBS} dwmapi.lib)

# Copy the UI files to <out>/<Config>/ui on every build, so UI-only edits
# just need a rebuild (no relink).
add_custom_target(${CEF_TARGET}_ui ALL
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          "${CMAKE_CURRENT_SOURCE_DIR}/ui" "${CEF_TARGET_OUT_DIR}/ui"
  SOURCES ${KIWI_UI_SRCS}
  COMMENT "Copying Kiwi UI files"
  VERBATIM)
add_dependencies(${CEF_TARGET} ${CEF_TARGET}_ui)

# Copy CEF runtime binaries and resources next to Kiwi.exe.
COPY_FILES("${CEF_TARGET}" "${CEF_BINARY_FILES}" "${CEF_BINARY_DIR}" "${CEF_TARGET_OUT_DIR}")
COPY_FILES("${CEF_TARGET}" "${CEF_RESOURCE_FILES}" "${CEF_RESOURCE_DIR}" "${CEF_TARGET_OUT_DIR}")

if(USE_SANDBOX)
  # LPAC ACLs required for Windows sandbox support.
  SET_LPAC_ACLS("${CEF_TARGET}")
endif()

PRINT_CEF_CONFIG()
