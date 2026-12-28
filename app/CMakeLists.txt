find_package(Qt6 REQUIRED COMPONENTS Widgets Network)
# Qt6::Gui links OpenGL (libOpenGL + libGLX) into every program that uses it, though the launcher never calls OpenGL: drop it, so the
# AppImage starts on systems without libopengl0 (Qt itself loads OpenGL at run time when it needs it).
if(UNIX AND NOT APPLE AND TARGET WrapOpenGL::WrapOpenGL)
    set_target_properties(WrapOpenGL::WrapOpenGL PROPERTIES INTERFACE_LINK_LIBRARIES "")
endif()
find_package(ZLIB REQUIRED)
qt_standard_project_setup()

# The build pipeline (unit splitting, compile scheduling), shared by the launcher and the tests.
add_library(kartrecomp_build STATIC src/unit_split.cpp src/unit_split.h src/build_runner.cpp src/build_runner.h
    src/nsp_info.cpp src/nsp_info.h src/keys_check.cpp src/keys_check.h src/setup_validate.cpp src/setup_validate.h src/setup_paths.cpp src/setup_paths.h src/storage.cpp src/storage.h src/zip_archive.cpp src/zip_archive.h src/verify_build.cpp src/verify_build.h src/game_package.cpp src/game_package.h src/ini_file.cpp src/ini_file.h src/setup_pipeline.cpp src/setup_pipeline.h src/mii_db.cpp src/mii_db.h src/menu_merge.cpp src/menu_merge.h src/aspect_ui.cpp src/aspect_ui.h src/update_logic.cpp src/update_logic.h src/emu_import.cpp src/emu_import.h src/settings_storage.cpp src/settings_storage.h
    src/mod_addon.cpp src/mod_addon.h src/text_merge.cpp src/text_merge.h src/ctgp_convert.cpp src/ctgp_convert.h
    src/ctgp_tables.cpp src/ctgp_tables.h src/ctgp_ceremony.cpp src/ctgp_ceremony.h src/game_status.cpp src/game_status.h src/plugin.cpp src/plugin.h src/achievements.cpp src/achievements.h src/more_cups.cpp src/more_cups.h src/track_mod.cpp src/track_mod.h src/kart_mod.cpp src/kart_mod.h src/mod_source.cpp src/mod_source.h src/course_photo.cpp src/course_photo.h src/plugin_migrate.cpp src/plugin_migrate.h src/char_mod.cpp src/char_mod.h src/bntx_edit.cpp src/bntx_edit.h src/layout_edit.cpp src/layout_edit.h)
find_package(ZLIB REQUIRED)
target_link_libraries(kartrecomp_build PUBLIC Qt6::Core ZLIB::ZLIB)
target_include_directories(kartrecomp_build PUBLIC src)

qt_add_executable(kartrecomp
    src/main.cpp
    src/plugin_tab.cpp src/emblem_preview.cpp src/emblem_preview.h
    src/cup_icon.cpp src/track_preview.cpp
    src/plugins_page.cpp
    src/plugins_page.h
    src/cup_icon.h
    src/achievements_page.cpp
    src/achievements_page.h
    src/plugin_tab.h
    src/discord_presence.cpp
    src/discord_presence.h
    src/ini_file.h
    src/game_package.h
    src/main_window.cpp
    src/controller_mapper.cpp
    src/stick_binding.cpp
    src/pad_view.cpp
    src/pad_view.h
    src/controller_mapper.h
    src/updater.cpp
    src/updater.h
    src/main_window.h
    src/setup_page.cpp
    src/setup_page.h
    src/mii_editor.cpp
    src/mii_render.cpp src/mii_suit.cpp src/mii_suit.h src/bfres_model.cpp src/bfres_model.h src/soft_raster.h src/kart_picture.cpp src/kart_picture.h src/launcher_style.cpp src/launcher_style.h src/launcher_chrome.cpp src/launcher_chrome.h
    src/launcher_language.cpp
    src/launcher_language.h
    src/mii_render.h
    src/mii_editor.h
    src/multiplayer_page.cpp
    src/multiplayer_page.h
    src/storage_page.cpp
    src/storage_page.h
    src/overlay_settings.cpp
    src/overlay_settings.h
    src/zip_archive.h
)
target_link_libraries(kartrecomp PRIVATE Qt6::Widgets Qt6::Network ZLIB::ZLIB kartrecomp_build)
# The launcher's translations (app/i18n, one per language the game ships), built into the program when Qt's translation tools are
# there; without them the launcher is English only. Qt's own texts (standard buttons, file dialogs) for the same languages ride along.
find_package(Qt6 QUIET OPTIONAL_COMPONENTS LinguistTools)
if(TARGET Qt6::lrelease)
    file(GLOB KARTRECOMP_TS ${CMAKE_CURRENT_SOURCE_DIR}/i18n/kartrecomp_*.ts)
    qt_add_lrelease(kartrecomp TS_FILES ${KARTRECOMP_TS} QM_FILES_OUTPUT_VARIABLE KARTRECOMP_QM)
    set(KARTRECOMP_QT_QM)
    foreach(lang de es fr it nl pt_BR ru ja ko zh_CN zh_TW)
        set(qm "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_TRANSLATIONS}/qtbase_${lang}.qm")
        if(EXISTS "${qm}")
            # Portuguese: Qt has only the Brazilian file; it is used for European Portuguese too.
            string(REPLACE "pt_BR" "pt" name "qtbase_${lang}.qm")
            configure_file("${qm}" "${CMAKE_CURRENT_BINARY_DIR}/${name}" COPYONLY)
            list(APPEND KARTRECOMP_QT_QM "${CMAKE_CURRENT_BINARY_DIR}/${name}")
        endif()
    endforeach()
    qt_add_resources(kartrecomp "kartrecomp_i18n" PREFIX "/i18n" BASE "${CMAKE_CURRENT_BINARY_DIR}" FILES ${KARTRECOMP_QM} ${KARTRECOMP_QT_QM})
endif()
# The project's logo (by tfundeca) as the launcher's window icon.
qt_add_resources(kartrecomp "launcher_fonts" PREFIX "/fonts" BASE "${CMAKE_CURRENT_SOURCE_DIR}/fonts" FILES "${CMAKE_CURRENT_SOURCE_DIR}/fonts/Saira.ttf" "${CMAKE_CURRENT_SOURCE_DIR}/fonts/Saira-Italic.ttf")
qt_add_resources(kartrecomp "launcher_images" PREFIX "/images" BASE "${CMAKE_CURRENT_SOURCE_DIR}/images" FILES "${CMAKE_CURRENT_SOURCE_DIR}/images/title-logo.png" "${CMAKE_CURRENT_SOURCE_DIR}/images/title-logo@2x.png" "${CMAKE_CURRENT_SOURCE_DIR}/images/title-logo-dark.png" "${CMAKE_CURRENT_SOURCE_DIR}/images/title-logo-dark@2x.png")
qt_add_resources(kartrecomp "kartrecomp_icon" PREFIX "/" BASE "${CMAKE_CURRENT_SOURCE_DIR}/../packaging" FILES "${CMAKE_CURRENT_SOURCE_DIR}/../packaging/kartrecomp.png")
# The plugins the launcher carries: an installed older copy is brought up to date (Plugin::UpdateBuiltIn).
qt_add_resources(kartrecomp "kartrecomp_plugins" PREFIX "/plugins" BASE "${CMAKE_CURRENT_SOURCE_DIR}/../plugins"
    FILES "${CMAKE_CURRENT_SOURCE_DIR}/../plugins/more-than-ctgp/plugin.json" "${CMAKE_CURRENT_SOURCE_DIR}/../plugins/more-than-ctgp/tabs/more.json" "${CMAKE_CURRENT_SOURCE_DIR}/../plugins/more-than-ctgp/icon.png")
# The launcher's own release tag, for the updater's order (a beta build says "BETA-0.2.5-7"; a release "v0.2.5").
set(KARTRECOMP_RELEASE_TAG "v0.2.8" CACHE STRING "Release tag this build belongs to (v0.2.8, BETA-0.2.8-1; the updater compares it with the release tags)")
# The app's Discord application (Rich Presence "Playing Racing 8 DX Recomp", art asset "kartrecomp"); public, not a secret.
set(KARTRECOMP_DISCORD_APP_ID "1585394158909268130" CACHE STRING "Discord application ID for Rich Presence (empty = the launcher asks for one)")
target_compile_definitions(kartrecomp PRIVATE PROJECT_VERSION_STRING="${PROJECT_VERSION}" PROJECT_RELEASE_TAG="${KARTRECOMP_RELEASE_TAG}" KARTRECOMP_DISCORD_APP_ID="${KARTRECOMP_DISCORD_APP_ID}")
set_target_properties(kartrecomp PROPERTIES WIN32_EXECUTABLE ON)
if (WIN32)
    target_sources(kartrecomp PRIVATE kartrecomp.rc) # the .exe icon
endif()
if (MSVC)
    target_compile_options(kartrecomp PRIVATE /W4 /utf-8)
else()
    target_compile_options(kartrecomp PRIVATE -Wall -Wextra)
endif()

# Command-line front end of the build pipeline.
add_executable(kartrecomp-build src/build_cli.cpp)
target_link_libraries(kartrecomp-build PRIVATE kartrecomp_build)

# The Setup page's pipeline from a shell.
add_executable(kartrecomp-setup src/setup_cli.cpp)
target_link_libraries(kartrecomp-setup PRIVATE kartrecomp_build)
if (WIN32)
    target_sources(kartrecomp-build PRIVATE kartrecomp.rc) # the logo as these .exe icons too
    target_sources(kartrecomp-setup PRIVATE kartrecomp.rc)
endif()
