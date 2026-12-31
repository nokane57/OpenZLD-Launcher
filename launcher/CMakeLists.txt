# Launcher : ne dépend ni du moteur ni de RT64, seulement de bibliothèques que RT64 embarque (SDL2, Dear ImGui, stb, nfd).
set(contrib ${OPENZLD_RT64_DIR}/src/contrib)

add_library(launcher_ui STATIC ${contrib}/imgui/imgui.cpp ${contrib}/imgui/imgui_draw.cpp ${contrib}/imgui/imgui_tables.cpp
  ${contrib}/imgui/imgui_widgets.cpp ${contrib}/imgui/backends/imgui_impl_sdl2.cpp ${contrib}/imgui/backends/imgui_impl_sdlrenderer2.cpp src/image.cpp src/music.cpp)
target_include_directories(launcher_ui SYSTEM PUBLIC ${contrib}/imgui ${contrib}/imgui/backends ${contrib}/stb)
target_link_libraries(launcher_ui PUBLIC ozld_sdl nfd ozld_core)

# Adresses et empreintes de ce que le launcher télécharge.
file(READ moteur.cfg tools_list)
file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/tools_list.hpp CONTENT "#pragma once\nconstexpr const char* kToolsList = R\"liste(@tools_list@)liste\";\n" @ONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS moteur.cfg)

add_library(launcher_core STATIC src/account.cpp src/library.cpp src/tools.cpp src/hardware.cpp src/update.cpp src/version.cpp)
target_compile_definitions(launcher_core PRIVATE OPENZLD_VERSION="${PROJECT_VERSION}")
target_include_directories(launcher_core SYSTEM PRIVATE ${contrib}) # lecture du JSON
target_include_directories(launcher_core PUBLIC src PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(launcher_core PUBLIC ozld_n64 ozld_settings ozld_mods ozld_trophies)
if(WIN32)
  target_link_libraries(launcher_core PUBLIC d3d11 dxgi d3dcompiler advapi32 crypt32) # composants de Windows, pour mesurer la carte graphique et protéger le jeton du compte
endif()

add_executable(openzld WIN32 src/main.cpp src/tray.cpp src/ui.cpp)
set_target_properties(openzld PROPERTIES OUTPUT_NAME "OpenZLD-Launcher")
if(WIN32)
  configure_file(res/version.rc.in ${CMAKE_CURRENT_BINARY_DIR}/version.rc @ONLY)
  target_sources(openzld PRIVATE res/openzld.rc ${CMAKE_CURRENT_BINARY_DIR}/version.rc)
  set_source_files_properties(res/openzld.rc PROPERTIES OBJECT_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/res/openzld.ico)
  target_link_libraries(openzld PRIVATE shell32 ole32 propsys)
endif()
target_link_libraries(openzld PRIVATE launcher_ui launcher_core ozld_trophies ozld_tool_entry)
add_dependencies(openzld runtime_dlls)

if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests)
  add_executable(launcher_tests tests/launcher_tests.cpp)
  target_include_directories(launcher_tests SYSTEM PRIVATE ${contrib}) # miniz, pour fabriquer des archives
  target_include_directories(launcher_tests SYSTEM PRIVATE ${contrib}/zstd/lib)
  target_link_libraries(launcher_tests PRIVATE launcher_ui launcher_core upscaler_core ozld_tool_entry libzstd_static)
  if(WIN32)
    # Mise à jour : un launcher d'une autre version, et un qui ne démarre pas.
    add_executable(launcher_suivant WIN32 src/main.cpp src/tray.cpp src/ui.cpp tests/version_suivante.cpp)
    target_link_libraries(launcher_suivant PRIVATE shell32 ole32 propsys launcher_ui launcher_core ozld_trophies ozld_tool_entry)
    add_executable(launcher_casse tests/casse.cpp)
    set_target_properties(launcher_suivant launcher_casse PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/essais)
    target_link_libraries(launcher_tests PRIVATE ws2_32)
    target_compile_definitions(launcher_tests PRIVATE LAUNCHER_ESSAIS="${CMAKE_CURRENT_BINARY_DIR}/essais")
    add_dependencies(launcher_tests launcher_suivant launcher_casse)
  endif()
  add_test(NAME launcher COMMAND launcher_tests ${CMAKE_CURRENT_BINARY_DIR} $<TARGET_FILE:openzld>)
  set_tests_properties(launcher PROPERTIES TIMEOUT 120)
  add_test(NAME launcher_mise_a_jour COMMAND launcher_tests ${CMAKE_CURRENT_BINARY_DIR} $<TARGET_FILE:openzld> maj)
  set_tests_properties(launcher_mise_a_jour PROPERTIES TIMEOUT 240)
endif()
