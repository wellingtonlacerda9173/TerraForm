cmake_minimum_required(VERSION 3.16)

# Sem isto, usar $<TARGET_FILE_DIR:TerraForma> no alvo que copia os assets faria esse alvo depender do
# proprio executavel - que ja depende dele.
if(POLICY CMP0112)
  cmake_policy(SET CMP0112 NEW)
endif()

# TERRAFORMA. Uma so' identidade, e ela nasce aqui: o nome e o numero de versao deste project()
# alimentam src/version.h (menu, titulo da janela) e src/version_rc.h (VERSIONINFO do executavel),
# ambos gerados por configure_file mais abaixo. Antes disto o jogo tinha cinco grafias diferentes do
# proprio nome espalhadas pelo codigo, e a principal ("TerraFormer 2D") dizia 2D num jogo 3D.
project(TerraForma VERSION 0.9.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Biblioteca do Visual C++ dentro do executavel: quem joga pode nao ter MSVCP140.dll e VCRUNTIME140.dll. Vem antes da raylib
# e do Jolt porque os tres tem de usar a mesma; a politica e' para a raylib, que pede um CMake antigo e ignoraria a escolha.
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Recursos do Windows (icone + metadados). Precisa da linguagem RC habilitada; fora do Windows o
# arquivo .rc simplesmente nao entra na build.
if(WIN32)
  enable_language(RC)
endif()

configure_file(${CMAKE_CURRENT_SOURCE_DIR}/src/version.h.in
               ${CMAKE_CURRENT_BINARY_DIR}/generated/version.h @ONLY)
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/src/version_rc.h.in
               ${CMAKE_CURRENT_SOURCE_DIR}/src/version_rc.h @ONLY)

# raylib (modernizacao: substitui Win32 + OpenGL 1.x fixed-function - ver plano em
# C:\Users\9173\.claude\plans\quero-refatorar-todo-o-serene-kazoo.md). Migracao completa:
# main() (plain, sem WinMain) + raylib cuida de janela/input/texto/textura/desenho; os poucos
# trechos que precisavam de shading por face/vertice customizado (render_cube_3d
# e as funcoes locais equivalentes em main.cpp) foram portados
# mecanicamente para rlgl (API de baixo nivel da raylib) em vez de reescritos contra a API
# de alto nivel.
include(FetchContent)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
  raylib
  GIT_REPOSITORY https://github.com/raysan5/raylib.git
  GIT_TAG 5.5
)
FetchContent_MakeAvailable(raylib)
# O fundo do titulo e' JPG, desligado por padrao na raylib.
target_compile_definitions(raylib PRIVATE SUPPORT_FILEFORMAT_JPG=1)

# Jolt Physics (licenca MIT, ver assets/CREDITS.md): corpos rigidos e o rover. So' src/physics/ conhece.
# Sem AVX: as opcoes dele sao PUBLIC e mudariam o codigo do jogo inteiro, que tem de abrir em maquina antiga.
foreach(jolt_off IN ITEMS
    TARGET_UNIT_TESTS TARGET_HELLO_WORLD TARGET_PERFORMANCE_TEST TARGET_SAMPLES TARGET_VIEWER
    ENABLE_ALL_WARNINGS OVERRIDE_CXX_FLAGS INTERPROCEDURAL_OPTIMIZATION
    GENERATE_DEBUG_SYMBOLS DEBUG_RENDERER_IN_DEBUG_AND_RELEASE PROFILER_IN_DEBUG_AND_RELEASE
    FLOATING_POINT_EXCEPTIONS_ENABLED ENABLE_OBJECT_STREAM ENABLE_INSTALL JPH_USE_DX12 JPH_USE_VK JPH_USE_CPU_COMPUTE
    USE_AVX512 USE_AVX2 USE_AVX USE_LZCNT USE_TZCNT USE_F16C USE_FMADD)
  set(${jolt_off} OFF CACHE BOOL "" FORCE)
endforeach()
set(CPP_EXCEPTIONS_ENABLED ON CACHE BOOL "" FORCE)
set(CPP_RTTI_ENABLED ON CACHE BOOL "" FORCE)
set(USE_STATIC_MSVC_RUNTIME_LIBRARY ON CACHE BOOL "" FORCE)
FetchContent_Declare(
  JoltPhysics
  # O arquivo da etiqueta, e nao o repositorio: o clone traz todos os ramos e passa de tres minutos.
  URL https://github.com/jrouwe/JoltPhysics/archive/refs/tags/v5.7.0.tar.gz
  URL_HASH SHA256=9a0a405f2375dc4bd9f72486c56e1cbc7794c6a62e42fc48fadea45dfc93dacc
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  SOURCE_SUBDIR Build
)
FetchContent_MakeAvailable(JoltPhysics)

# ---- Fontes ----
# O jogo inteiro mora na biblioteca terraforma_core, usada por dois executaveis: o jogo e os testes.
# So' o ponto de entrada (app_main.cpp) fica de fora, senao os testes teriam dois main().
#
# GLOB com CONFIGURE_DEPENDS no lugar da lista manual: um .cpp novo em src/ (ou numa subpasta) entra
# na proxima build sozinho, sem ninguem editar este arquivo.
file(GLOB_RECURSE TERRAFORMA_CORE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")
list(REMOVE_ITEM TERRAFORMA_CORE_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/app_main.cpp")

add_library(terraforma_core STATIC ${TERRAFORMA_CORE_SOURCES})
# generated/ = header de versao (src/version.h.in -> build/generated/version.h)
target_include_directories(terraforma_core PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/src"
  "${CMAKE_CURRENT_BINARY_DIR}/generated")

add_executable(TerraForma WIN32 src/app_main.cpp)
target_link_libraries(TerraForma PRIVATE terraforma_core)
if(WIN32)
  target_sources(TerraForma PRIVATE terraforma.rc)
endif()

if(MSVC)
  target_compile_definitions(terraforma_core PUBLIC _CRT_SECURE_NO_WARNINGS)
  target_compile_options(terraforma_core PUBLIC /utf-8)   # textos da interface com acento
  # opengl32/gdi32/user32/kernel32 removed: raylib's own CMake target already provides these
  # as transitive/interface link dependencies (confirmed via an actual build in this session -
  # they appear in the real link command even without an explicit entry here). Keeping our own
  # explicit entries alongside raylib's caused a LNK2005 ShowCursor collision (raylib.h defines
  # its own ShowCursor() with the same name as user32's WinAPI ShowCursor(), and having two
  # separate reference paths to user32.lib in the same link pulled in conflicting object code
  # for it) - dropping the redundant explicit entries resolves it.
  #
  # MERGE upstream: a versao do upstream reintroduzia esses quatro libs explicitamente. Nao foi
  # aceita justamente por causa do LNK2005 acima - o erro e' reproduzivel e a remocao e' o
  # conserto. O que a versao do upstream tinha de novo e util era o ramo Linux, preservado abaixo.
  target_link_libraries(terraforma_core PUBLIC raylib)
  # main() replaces WinMain now; these flags keep the console window from appearing on
  # Windows, matching the WIN32 keyword above on add_executable().
  target_link_options(TerraForma PRIVATE "/SUBSYSTEM:WINDOWS" "/ENTRY:mainCRTStartup")
elseif(WIN32)
  # Windows sem MSVC (MinGW): tambem depende so' do alvo do raylib.
  target_link_libraries(terraforma_core PUBLIC raylib)
else()
  # Linux/Unix - vem do upstream. O lado deste branch so' tinha `raylib` aqui, o que nao basta
  # fora do Windows: sem GL/X11 o link falha em Linux.
  target_link_libraries(terraforma_core PUBLIC raylib GL X11)
endif()

# ---- Assets ao lado do executavel ----
# Alvo proprio em vez de POST_BUILD do TerraForma: POST_BUILD so' roda quando o exe e' linkado de
# novo, e trocar apenas uma textura nao relinka nada - o jogo abriria com a versao antiga dela.
# Copia a pasta inteira, entao subpasta que ainda nao existe nao e' erro.
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.26)
  set(TERRAFORMA_COPY_ASSETS copy_directory_if_different)
else()
  set(TERRAFORMA_COPY_ASSETS copy_directory)
endif()
add_custom_target(terraforma_assets ALL
  COMMAND ${CMAKE_COMMAND} -E ${TERRAFORMA_COPY_ASSETS}
          "${CMAKE_CURRENT_SOURCE_DIR}/assets" "$<TARGET_FILE_DIR:TerraForma>/assets"
  COMMENT "Copiando assets alterados"
  VERBATIM)
add_dependencies(TerraForma terraforma_assets)

# ---- Testes ----
# Um executavel de console so', e um teste do ctest por arquivo tests/test_<grupo>.cpp: o grupo e' o
# filtro passado ao executavel. Arquivo novo entra sozinho nas duas coisas.
enable_testing()
file(GLOB TERRAFORMA_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp")
add_executable(terraforma_tests ${TERRAFORMA_TEST_SOURCES})
target_link_libraries(terraforma_tests PRIVATE terraforma_core)
target_compile_definitions(terraforma_tests PRIVATE
  TERRAFORMA_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
add_dependencies(terraforma_tests terraforma_assets)
foreach(test_source IN LISTS TERRAFORMA_TEST_SOURCES)
  get_filename_component(test_file "${test_source}" NAME_WE)
  if(test_file MATCHES "^test_(.+)$")
    add_test(NAME ${CMAKE_MATCH_1} COMMAND terraforma_tests "${CMAKE_MATCH_1}/")
  endif()
endforeach()

target_link_libraries(terraforma_core PRIVATE Jolt)

message(STATUS "Configured ${PROJECT_NAME} ${PROJECT_VERSION} - raylib")
