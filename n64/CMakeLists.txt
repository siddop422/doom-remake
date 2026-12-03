cmake_minimum_required(VERSION 3.25)
project(SIDD64 VERSION 0.3.0 LANGUAGES C CXX)
include(CTest)

if(NOT WIN32)
  message(FATAL_ERROR "SIDD64's first native frontend target is Windows 10/11 x64.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option(SIDD64_ENABLE_MINIDUMPS "Write Windows minidumps after an unhandled crash" ON)
set(SIDD64_CORE_PATH "" CACHE FILEPATH "Windows x64 Mupen64Plus-Next Libretro DLL to embed in SIDD64.exe")
if(SIDD64_CORE_PATH)
  if(NOT EXISTS "${SIDD64_CORE_PATH}")
    message(FATAL_ERROR "SIDD64_CORE_PATH does not exist: ${SIDD64_CORE_PATH}")
  endif()
  enable_language(RC)
  file(TO_CMAKE_PATH "${SIDD64_CORE_PATH}" SIDD64_CORE_RESOURCE_PATH)
  configure_file(src/sidd64_core.rc.in "${CMAKE_BINARY_DIR}/sidd64_core.rc" @ONLY)
endif()

include(FetchContent)
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
  SDL3
  GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
  GIT_TAG release-3.2.10
  GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(SDL3)

FetchContent_Declare(
  imgui
  GIT_REPOSITORY https://github.com/ocornut/imgui.git
  GIT_TAG v1.91.9
  GIT_SHALLOW TRUE
)
# Dear ImGui has no project-level build target; MakeAvailable fetches the
# source tree without introducing a second application or image-asset pipeline.
FetchContent_MakeAvailable(imgui)

if(NOT EXISTS "${imgui_SOURCE_DIR}/imgui.cpp")
  message(FATAL_ERROR "Dear ImGui source checkout is incomplete.")
endif()

add_library(sidd64_imgui STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp
  ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
)
target_include_directories(sidd64_imgui PUBLIC
  ${imgui_SOURCE_DIR}
  ${imgui_SOURCE_DIR}/backends
)
target_link_libraries(sidd64_imgui PUBLIC SDL3::SDL3)
target_compile_definitions(sidd64_imgui PUBLIC IMGUI_DISABLE_DEMO_WINDOWS)

add_executable(sidd64 WIN32
  src/main.cpp
  src/app.cpp
  src/rom_file.cpp
  src/settings.cpp
  src/logger.cpp
  src/crash_handler_win.cpp
  src/n64_core.cpp
)
target_include_directories(sidd64 PRIVATE src third_party/libretro)
target_link_libraries(sidd64 PRIVATE SDL3::SDL3 sidd64_imgui comdlg32 dbghelp shell32 opengl32)
if(SIDD64_CORE_PATH)
  target_sources(sidd64 PRIVATE "${CMAKE_BINARY_DIR}/sidd64_core.rc")
  target_compile_definitions(sidd64 PRIVATE SIDD64_HAS_EMBEDDED_CORE)
endif()
target_compile_definitions(sidd64 PRIVATE
  UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX
  SIDD64_VERSION="${PROJECT_VERSION}"
  $<$<BOOL:${SIDD64_ENABLE_MINIDUMPS}>:SIDD64_ENABLE_MINIDUMPS>
)
if(MSVC)
  target_compile_options(sidd64 PRIVATE /W4 /permissive- /EHsc /O2 /Gy /Gw)
  target_link_options(sidd64 PRIVATE /OPT:REF /OPT:ICF)
  set_property(TARGET sidd64 PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
endif()

set_target_properties(sidd64 PROPERTIES
  OUTPUT_NAME "SIDD64"
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/out"
)
install(TARGETS sidd64 RUNTIME DESTINATION .)
install(FILES README.md CORE_PLAN.md DESTINATION docs)
install(FILES portable.flag DESTINATION . OPTIONAL)

message(STATUS "SIDD64 configured with the bundled Mupen64Plus-Next Libretro host.")

if(BUILD_TESTING)
  add_executable(sidd64_rom_tests
    tests/rom_file_tests.cpp
    src/rom_file.cpp
  )
  target_include_directories(sidd64_rom_tests PRIVATE src)
  add_test(NAME sidd64_rom_file_tests COMMAND sidd64_rom_tests)

  add_executable(sidd64_core_smoke
    tests/core_smoke.cpp
    src/n64_core.cpp
    src/logger.cpp
  )
  target_include_directories(sidd64_core_smoke PRIVATE src third_party/libretro)
  target_link_libraries(sidd64_core_smoke PRIVATE SDL3::SDL3 opengl32)
  target_compile_definitions(sidd64_core_smoke PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
  if(SIDD64_CORE_PATH)
    target_sources(sidd64_core_smoke PRIVATE "${CMAKE_BINARY_DIR}/sidd64_core.rc")
    target_compile_definitions(sidd64_core_smoke PRIVATE SIDD64_HAS_EMBEDDED_CORE)
  endif()
  if(SIDD64_CORE_PATH)
    add_test(NAME sidd64_core_loader_smoke
      COMMAND sidd64_core_smoke "${CMAKE_BINARY_DIR}/core-smoke-data"
    )
  endif()
endif()
