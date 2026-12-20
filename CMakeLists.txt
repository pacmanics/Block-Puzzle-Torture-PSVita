cmake_minimum_required(VERSION 3.16)
project(BlockPuzzle VERSION 1.0.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra -Wpedantic -Werror)
set(ASSETS "${CMAKE_SOURCE_DIR}/build/assets")
set(GAME native/game.cpp native/generator.cpp)
if(CMAKE_CROSSCOMPILING)
  include("$ENV{VITASDK}/share/vita.cmake")
  add_executable(puzzle native/main.cpp native/session.cpp native/render.cpp native/cinematic.cpp native/sound.cpp
                 native/platform.cpp native/audio.cpp native/save.cpp ${GAME})
  target_include_directories(puzzle PRIVATE native "${ASSETS}")
  target_link_libraries(puzzle vita2d png jpeg z m SceAppMgr_stub SceDisplay_stub SceGxm_stub SceSysmodule_stub
    SceCtrl_stub SceTouch_stub ScePgf_stub ScePvf_stub SceCommonDialog_stub SceAppUtil_stub
    SceAudio_stub SceIofilemgr_stub SceLibKernel_stub SceKernelThreadMgr_stub)
  vita_create_self(eboot.bin puzzle)
  vita_create_vpk(block-puzzle-torture-vita-v1.0.0.vpk BLKPUZPAC eboot.bin
    VERSION 01.00 NAME "Block Puzzle Torture"
    FILE "${ASSETS}/stage.png" stage.png
    FILE "${ASSETS}/menu.png" menu.png
    FILE "${ASSETS}/blades.png" blades.png
    FILE "${ASSETS}/rescue.png" rescue.png
    FILE "${ASSETS}/bin-exterior.jpg" bin-exterior.jpg
    FILE "${ASSETS}/bin-interior.jpg" bin-interior.jpg
    FILE "${ASSETS}/kiln-flight.jpg" kiln-flight.jpg
    FILE "${ASSETS}/kiln-kiln.jpg" kiln-kiln.jpg
    FILE "${ASSETS}/kiln-ground.jpg" kiln-ground.jpg
    FILE "${ASSETS}/kiln-motion.dat" kiln-motion.dat
    FILE "${ASSETS}/kiln-pour.dat" kiln-pour.dat
    FILE "${ASSETS}/steel.png" steel.png
    FILE "${ASSETS}/cuts.png" cuts.png
    FILE "${ASSETS}/icon0.png" sce_sys/icon0.png
    FILE "${ASSETS}/bg.png" sce_sys/livearea/contents/bg.png
    FILE "${ASSETS}/startup.png" sce_sys/livearea/contents/startup.png
    FILE sce_sys/livearea/contents/template.xml sce_sys/livearea/contents/template.xml
    FILE "${ASSETS}/levels.dat" levels.dat
    FILE "${ASSETS}/faces.png" faces.png
    FILE "${ASSETS}/material.png" material.png
    FILE "${ASSETS}/tools.png" tools.png
    FILE "${ASSETS}/labels.png" labels.png
    FILE "${ASSETS}/logo.png" logo.png
    FILE "${ASSETS}/title.png" title.png
    FILE "${ASSETS}/edition.png" edition.png
    FILE "${ASSETS}/sound.dat" sound.dat
    FILE CREDITS.md CREDITS.md
    FILE licenses/libvita2d.txt licenses/libvita2d.txt
    FILE licenses/libpng.txt licenses/libpng.txt
    FILE licenses/zlib.txt licenses/zlib.txt
    FILE THIRD-PARTY-NOTICES.md THIRD-PARTY-NOTICES.md)
else()
  enable_testing()
  function(host_test name)
    add_executable(${name}_tests tests/${name}.cpp ${ARGN})
    target_include_directories(${name}_tests PRIVATE native)
    target_compile_options(${name}_tests PRIVATE -UNDEBUG)
    add_test(NAME ${name} COMMAND ${name}_tests WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
  endfunction()
  host_test(input native/audio.cpp)
  host_test(save native/save.cpp)
  host_test(game ${GAME})
  host_test(motion ${GAME})
  host_test(view ${GAME})
  host_test(sound native/sound.cpp)
endif()
