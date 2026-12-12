cmake_minimum_required(VERSION 3.21)

project(RECreate VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(APPLE)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version")
endif()

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Test)

# miniz (MIT) for writing zip files, plus a helper to set unix permissions on entries
add_library(miniz STATIC third_party/miniz/miniz_unix_mode.c)
target_include_directories(miniz PUBLIC third_party/miniz)
set_target_properties(miniz PROPERTIES POSITION_INDEPENDENT_CODE ON)

# stb (public domain / MIT) and nlohmann/json (MIT), used by the media library from re-edit
add_library(stb_image STATIC third_party/stb/stb.cpp)
target_include_directories(stb_image PUBLIC third_party/stb)
set_target_properties(stb_image PROPERTIES POSITION_INDEPENDENT_CODE ON)

# re-edit's media library (Apache 2.0), unchanged: shared with RE Edit (same folder and index)
add_library(reedit_media STATIC third_party/re-edit/re/edit/MediaLibrary.h third_party/re-edit/re/edit/MediaLibrary.cpp)
target_include_directories(reedit_media PUBLIC third_party/re-edit third_party/re-edit/re/edit third_party/nlohmann)
target_link_libraries(reedit_media PUBLIC stb_image)
target_compile_features(reedit_media PUBLIC cxx_std_17)

# Everything except the UI, so tests can link it
add_library(recreate_core STATIC
  src/Element.h src/Element.cpp
  src/OptionStrip.h src/OptionStrip.cpp
  src/Jacks.h src/Jacks.cpp
  src/REInfo.h src/REInfo.cpp
  src/Generator.h src/Generator.cpp
  src/ProjectWriter.h src/ProjectWriter.cpp
  src/ProjectFile.h src/ProjectFile.cpp
  src/BuildSheet.h src/BuildSheet.cpp
  resources/templates.qrc
)
target_include_directories(recreate_core PUBLIC src)
target_link_libraries(recreate_core PUBLIC Qt6::Core Qt6::Gui reedit_media PRIVATE miniz)

# app icon (drawn by tools/make_icon.py)
set(RECREATE_ICNS "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon/RECreate.icns")
set_source_files_properties("${RECREATE_ICNS}" PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")

qt_add_executable(RECreate MACOSX_BUNDLE
  src/main.cpp
  src/MainWindow.h src/MainWindow.cpp
  src/MediaLibraryWidget.h src/MediaLibraryWidget.cpp
  src/PanelEditor.h src/PanelEditor.cpp
  src/JackDialog.h src/JackDialog.cpp
  src/Section.h src/Section.cpp src/BigIndicatorStyle.h
  src/BuildSheetWidget.h src/BuildSheetWidget.cpp
  src/ReconPreview.h src/ReconPreview.cpp
  resources/icon.qrc
  "${RECREATE_ICNS}"
)
target_link_libraries(RECreate PRIVATE recreate_core Qt6::Widgets)

# Optional, for your own copy of RE Create: the RE SDK (and the RE2DRender in it) built into the app, so Preview in
# Recon needs nothing else. The SDK licence does not allow giving it to others: never distribute a build made with this.
# Examples, Documentation and RE2DPreview are left out.
set(RECREATE_EMBED_SDK "" CACHE PATH "RE SDK folder (with API and Tools) to build into the app, for your own use only")
set(RECREATE_EMBED_RE2DRENDER "" CACHE PATH "RE2DRender folder to build into the app, when it is not in the SDK folder")
if(APPLE)
  set(RECREATE_RESOURCES "$<TARGET_BUNDLE_CONTENT_DIR:RECreate>/Resources")
else()
  set(RECREATE_RESOURCES "$<TARGET_FILE_DIR:RECreate>")
endif()
find_program(RECREATE_RSYNC rsync)
foreach(embed SDK RE2DRENDER)
  if(RECREATE_EMBED_${embed})
    if(embed STREQUAL "SDK")
      set(dest "SDK")
    else()
      set(dest "RE2DRender")
    endif()
    if(NOT IS_DIRECTORY "${RECREATE_EMBED_${embed}}")
      message(FATAL_ERROR "RECREATE_EMBED_${embed}: ${RECREATE_EMBED_${embed}} is not a folder")
    endif()
    message(STATUS "RE Create: building ${RECREATE_EMBED_${embed}} into the app (${dest}), for your own use only")
    if(RECREATE_RSYNC)
      # only what changed is copied
      add_custom_command(TARGET RECreate POST_BUILD
        COMMAND "${RECREATE_RSYNC}" -a --delete --exclude Examples --exclude Documentation --exclude "RE2DPreview*"
                "${RECREATE_EMBED_${embed}}/" "${RECREATE_RESOURCES}/${dest}/"
        VERBATIM)
    else()
      add_custom_command(TARGET RECreate POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_directory "${RECREATE_EMBED_${embed}}" "${RECREATE_RESOURCES}/${dest}"
        VERBATIM)
    endif()
  endif()
endforeach()
# macOS: Qt, its libraries and cmake go into the app, so it runs without Homebrew or Qt. After the SDK (it signs the app).
if(APPLE)
  option(RECREATE_BUNDLE "Build Qt and cmake into the app" ON)
  if(RECREATE_BUNDLE)
    get_target_property(RECREATE_COCOA Qt6::QCocoaIntegrationPlugin LOCATION)
    get_filename_component(RECREATE_QT_PLUGINS "${RECREATE_COCOA}/../.." ABSOLUTE)
    find_program(RECREATE_MACDEPLOYQT macdeployqt HINTS "${QT6_INSTALL_PREFIX}/bin")
    if(NOT RECREATE_MACDEPLOYQT)
      message(FATAL_ERROR "macdeployqt not found: install Qt's tools, or configure with -DRECREATE_BUNDLE=OFF")
    endif()
    add_custom_command(TARGET RECreate POST_BUILD
      COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/scripts/bundle-macos.sh" "$<TARGET_BUNDLE_DIR:RECreate>"
              "${RECREATE_MACDEPLOYQT}" "${RECREATE_QT_PLUGINS}" "${CMAKE_COMMAND}"
      VERBATIM)
    set_property(TARGET RECreate APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/scripts/bundle-macos.sh")
  endif()
endif()
target_compile_definitions(RECreate PRIVATE RECREATE_VERSION="${PROJECT_VERSION}")
set_target_properties(RECreate PROPERTIES
  OUTPUT_NAME "RE Create"
  MACOSX_BUNDLE_GUI_IDENTIFIER "com.recreate.RECreate"
  MACOSX_BUNDLE_ICON_FILE "RECreate.icns"
  MACOSX_BUNDLE_BUNDLE_NAME "RE Create"
  MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
  MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
)

enable_testing()
qt_add_executable(test_generator tests/test_generator.cpp)
target_link_libraries(test_generator PRIVATE recreate_core miniz Qt6::Test)
target_compile_definitions(test_generator PRIVATE RECREATE_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
add_test(NAME test_generator COMMAND test_generator)

# the Element panel, driven like a user does
qt_add_executable(test_editor tests/test_editor.cpp src/PanelEditor.h src/PanelEditor.cpp src/JackDialog.h src/JackDialog.cpp src/Section.h src/Section.cpp
                  src/ReconPreview.h src/ReconPreview.cpp
                  src/MediaLibraryWidget.h src/MediaLibraryWidget.cpp)
target_link_libraries(test_editor PRIVATE recreate_core Qt6::Widgets Qt6::Test)
add_test(NAME test_editor COMMAND test_editor)
set_tests_properties(test_editor PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# re-edit's own media library tests, unchanged
add_executable(test_reedit_media tests/re-edit/TestMediaLibrary.cpp tests/gtest-shim/main.cpp)
target_include_directories(test_reedit_media PRIVATE tests/gtest-shim)
target_link_libraries(test_reedit_media PRIVATE reedit_media)
add_test(NAME test_reedit_media COMMAND test_reedit_media)
set_tests_properties(test_generator PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# With Lua installed: load the Lua files of a project with elements and check that they agree with each other
find_program(RECREATE_LUA NAMES lua lua5.4 lua5.3)
if(RECREATE_LUA)
  add_test(NAME check_elements_lua
    COMMAND sh -c "rm -rf elements-out && mkdir elements-out && RECREATE_DUMP_DIR=elements-out \"$<TARGET_FILE:test_generator>\" elementsGolden >/dev/null && \"${RECREATE_LUA}\" \"${CMAKE_CURRENT_SOURCE_DIR}/tests/check_project.lua\" elements-out/com.acmeaudio.TestDev-plugin"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
  set_tests_properties(check_elements_lua PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  add_test(NAME check_labels_lua
    COMMAND sh -c "rm -rf labels-out && mkdir labels-out && RECREATE_DUMP_DIR=labels-out \"$<TARGET_FILE:test_generator>\" elementsLabels >/dev/null && \"${RECREATE_LUA}\" \"${CMAKE_CURRENT_SOURCE_DIR}/tests/check_project.lua\" labels-out/com.acmeaudio.LblDev-plugin"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
  set_tests_properties(check_labels_lua PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  add_test(NAME check_settings_lua
    COMMAND sh -c "rm -rf settings-out && mkdir settings-out && RECREATE_DUMP_DIR=settings-out \"$<TARGET_FILE:test_generator>\" elementsSettings >/dev/null && \"${RECREATE_LUA}\" \"${CMAKE_CURRENT_SOURCE_DIR}/tests/check_project.lua\" settings-out/com.acmeaudio.SetDev-plugin"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
  set_tests_properties(check_settings_lua PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  add_test(NAME check_jacks_lua
    COMMAND sh -c "rm -rf jacks-out && mkdir jacks-out && RECREATE_DUMP_DIR=jacks-out \"$<TARGET_FILE:test_generator>\" jackLabels >/dev/null && \"${RECREATE_LUA}\" \"${CMAKE_CURRENT_SOURCE_DIR}/tests/check_project.lua\" jacks-out/com.acmeaudio.JackDev-plugin"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
  set_tests_properties(check_jacks_lua PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
