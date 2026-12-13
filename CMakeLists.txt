cmake_minimum_required(VERSION 3.16)
project(surco VERSION 0.4.0 DESCRIPTION "Reproductor de música local con portadas, discos y letras" LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# raylib (vendored). On Linux the bundled GLFW is built for Wayland and, when
# the X11 development headers exist, for X11 too.
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
set(CUSTOMIZE_BUILD OFF CACHE BOOL "" FORCE)
if(UNIX AND NOT APPLE)
  find_path(SURCO_XRANDR_H X11/extensions/Xrandr.h)
  find_path(SURCO_XCURSOR_H X11/Xcursor/Xcursor.h)
  if(SURCO_XRANDR_H AND SURCO_XCURSOR_H)
    set(GLFW_BUILD_X11 ON CACHE BOOL "" FORCE)
  else()
    message(STATUS "Sin cabeceras X11 completas: GLFW solo con Wayland")
    set(GLFW_BUILD_X11 OFF CACHE BOOL "" FORCE)
  endif()
  set(GLFW_BUILD_WAYLAND ON CACHE BOOL "" FORCE)
endif()
add_subdirectory(third_party/raylib EXCLUDE_FROM_ALL)

# Layers (each one only depends on the ones above it):
#   core  — library, formats (ID3, .surco), lyrics, audio player, images, OS
#   ui    — text rendering, drawing of covers/discs, widgets and theme
#   app   — state, actions, the shell around the views, and the views
set(SURCO_WARNINGS -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Wno-format-truncation -Wno-sign-compare)

add_library(surco_core STATIC
  src/core/platform.c src/core/library.c src/core/id3.c src/core/pack.c
  src/core/lyrics.c src/core/player.c src/core/imaging.c src/core/i18n.c)
if(WIN32)
  target_sources(surco_core PRIVATE src/core/platform_win.c)
endif()
target_include_directories(surco_core PUBLIC src/core PRIVATE third_party/raylib/src/external)
target_link_libraries(surco_core PUBLIC raylib)
if(UNIX)
  target_link_libraries(surco_core PUBLIC m pthread)
endif()

add_library(surco_ui STATIC
  src/gfx/text.c src/gfx/art.c src/ui/ui.c src/ui/icons.c src/ui/widgets.c src/ui/textedit.c)
target_include_directories(surco_ui PUBLIC src/gfx src/ui PRIVATE third_party/raylib/src/external)
target_link_libraries(surco_ui PUBLIC surco_core)

set(SURCO_SOURCES
  src/app/main.c src/app/app.c src/app/shell.c src/app/components.c src/app/devtools.c
  src/views/home.c src/views/library.c src/views/album.c src/views/artists.c
  src/views/nowplaying.c src/views/studio.c)
if(WIN32)
  list(APPEND SURCO_SOURCES packaging/windows/surco.rc)
  enable_language(RC)
endif()

add_executable(surco ${SURCO_SOURCES})
if(MINGW)
  # one self-contained .exe: no libgcc / winpthread DLLs next to it
  target_link_options(surco PRIVATE -static -static-libgcc)
endif()
target_compile_definitions(surco PRIVATE SURCO_VERSION="${PROJECT_VERSION}")
target_include_directories(surco PRIVATE src/app)
target_link_libraries(surco PRIVATE surco_ui)
if(WIN32)
  target_link_libraries(surco PRIVATE comdlg32 ole32 shell32)
  set_target_properties(surco PROPERTIES WIN32_EXECUTABLE ON)
endif()
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  foreach(t surco_core surco_ui surco)
    target_compile_options(${t} PRIVATE ${SURCO_WARNINGS})
  endforeach()
endif()

# Assets next to the binary for running from the build tree.
add_custom_command(TARGET surco POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:surco>/assets)

include(GNUInstallDirs)
install(TARGETS surco RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY assets/ DESTINATION ${CMAKE_INSTALL_DATADIR}/surco/assets)
install(FILES packaging/linux/surco.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES assets/icon.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps RENAME surco.png)
install(FILES packaging/linux/surco-mime.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/mime/packages RENAME surco.xml)

# ---- packages (cpack): Windows installer + portable zip, Fedora RPM
set(CPACK_PACKAGE_NAME "surco")
set(CPACK_PACKAGE_VENDOR "Surco")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${PROJECT_DESCRIPTION}")
set(CPACK_PACKAGE_CONTACT "https://github.com/YoEl-Zomb01d3/surco-app/issues")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_SOURCE_DIR}/LICENSE")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "Surco")
set(CPACK_PACKAGE_EXECUTABLES "surco;Surco")
set(CPACK_STRIP_FILES ON)
if(WIN32)
  set(CPACK_GENERATOR "NSIS;ZIP")
  set(CPACK_PACKAGE_FILE_NAME "Surco-${PROJECT_VERSION}-win64")
  set(CPACK_NSIS_DISPLAY_NAME "Surco")
  set(CPACK_NSIS_PACKAGE_NAME "Surco")
  set(CPACK_NSIS_MUI_ICON "${CMAKE_SOURCE_DIR}/packaging/windows/surco.ico")
  set(CPACK_NSIS_MUI_UNIICON "${CMAKE_SOURCE_DIR}/packaging/windows/surco.ico")
  set(CPACK_NSIS_INSTALLED_ICON_NAME "bin\\\\surco.exe")
  set(CPACK_NSIS_CREATE_ICONS_EXTRA "CreateShortCut '$DESKTOP\\\\Surco.lnk' '$INSTDIR\\\\bin\\\\surco.exe'")
  set(CPACK_NSIS_DELETE_ICONS_EXTRA "Delete '$DESKTOP\\\\Surco.lnk'")
  set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
else()
  set(CPACK_GENERATOR "RPM")
  set(CPACK_RPM_PACKAGE_LICENSE "MIT")
  set(CPACK_RPM_FILE_NAME RPM-DEFAULT)
  set(CPACK_RPM_PACKAGE_URL "https://github.com/YoEl-Zomb01d3/surco-app")
  set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION /usr/share/applications /usr/share/icons /usr/share/icons/hicolor
      /usr/share/icons/hicolor/256x256 /usr/share/icons/hicolor/256x256/apps /usr/share/mime /usr/share/mime/packages)
endif()
include(CPack)
