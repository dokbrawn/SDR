cmake_minimum_required(VERSION 3.16)
project(pluto_sdr VERSION 0.5.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(Threads REQUIRED)

add_library(backend STATIC src/dsp/sdr.cpp src/dsp/dsp.cpp)
target_include_directories(backend PUBLIC src/dsp)
target_link_libraries(backend PUBLIC Threads::Threads)
target_compile_options(backend PRIVATE -Wall -Wextra)

find_package(PkgConfig QUIET)
if(PKG_CONFIG_FOUND)
  pkg_check_modules(SOAPY_PC QUIET SoapySDR)
endif()

if(SOAPY_PC_FOUND)
  add_executable(pluto_link src/sdr/main.c)
  target_include_directories(pluto_link PRIVATE ${SOAPY_PC_INCLUDE_DIRS})
  target_link_directories(pluto_link PRIVATE ${SOAPY_PC_LIBRARY_DIRS})
  target_link_libraries(pluto_link PRIVATE ${SOAPY_PC_LIBRARIES} m)
  target_compile_options(pluto_link PRIVATE -Wall -Wextra ${SOAPY_PC_CFLAGS_OTHER})
else()
  find_package(SoapySDR CONFIG QUIET)
  if(SoapySDR_FOUND)
    add_executable(pluto_link src/sdr/main.c)
    target_include_directories(pluto_link PRIVATE ${SoapySDR_INCLUDE_DIRS})
    target_link_directories(pluto_link PRIVATE ${SoapySDR_LIBRARY_DIRS})
    target_link_libraries(pluto_link PRIVATE ${SoapySDR_LIBRARIES} m)
    target_compile_options(pluto_link PRIVATE -Wall -Wextra)
  endif()
endif()

find_package(SDL2 QUIET)
find_package(OpenGL QUIET)
if(SDL2_FOUND AND OpenGL_FOUND)
  set(IMGUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/imgui")
  set(IMPLOT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/implot")

  add_library(imgui_implot STATIC
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdl2.cpp
    ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
    ${IMPLOT_DIR}/implot.cpp
    ${IMPLOT_DIR}/implot_items.cpp)
  target_include_directories(imgui_implot PUBLIC ${IMGUI_DIR} ${IMPLOT_DIR} ${SDL2_INCLUDE_DIRS})
  target_link_libraries(imgui_implot PUBLIC ${SDL2_LIBRARIES} OpenGL::GL)
  target_compile_options(imgui_implot PRIVATE -fPIC)

  add_executable(pluto_gui
    src/main.cpp
    src/app.cpp
    src/ui/ui_widgets.cpp
    src/ui/ui_scenes.cpp)
  target_include_directories(pluto_gui PRIVATE src src/ui)
  target_link_libraries(pluto_gui PRIVATE backend imgui_implot)
  target_compile_options(pluto_gui PRIVATE -Wall -Wextra)
endif()

enable_testing()
add_executable(test_sync tests/test_sync.cpp)
target_link_libraries(test_sync PRIVATE backend)
target_compile_options(test_sync PRIVATE -Wall -Wextra)
add_test(NAME sync COMMAND test_sync)
