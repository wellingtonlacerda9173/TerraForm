cmake_minimum_required(VERSION 3.16)

# Visualizador de personagens: abre um GLB em janela oculta e grava PNGs. Ver README na pasta
# tools/characters. Projeto independente do jogo de proposito: nada aqui entra no executavel final.
project(ModelViewer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
  raylib
  GIT_REPOSITORY https://github.com/raysan5/raylib.git
  GIT_TAG 5.5
)
FetchContent_MakeAvailable(raylib)

add_executable(model_viewer src/main.cpp)
target_compile_definitions(model_viewer PRIVATE SHADER_DIR="${CMAKE_CURRENT_SOURCE_DIR}/shaders")
target_link_libraries(model_viewer PRIVATE raylib)
if(MSVC)
  target_compile_definitions(model_viewer PRIVATE _CRT_SECURE_NO_WARNINGS)
  target_compile_options(model_viewer PRIVATE /W4 /utf-8)
elseif(UNIX)
  target_link_libraries(model_viewer PRIVATE GL X11)
endif()
