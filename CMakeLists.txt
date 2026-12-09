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

# Everything except the UI, so tests can link it
add_library(recreate_core STATIC
  src/Element.h src/Element.cpp
  src/REInfo.h src/REInfo.cpp
  src/Generator.h src/Generator.cpp
  src/ProjectWriter.h src/ProjectWriter.cpp
  resources/templates.qrc
)
target_include_directories(recreate_core PUBLIC src)
target_link_libraries(recreate_core PUBLIC Qt6::Core Qt6::Gui PRIVATE miniz)

# app icon (drawn by tools/make_icon.py)
set(RECREATE_ICNS "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon/RECreate.icns")
set_source_files_properties("${RECREATE_ICNS}" PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")

qt_add_executable(RECreate MACOSX_BUNDLE
  src/main.cpp
  src/MainWindow.h src/MainWindow.cpp
  resources/icon.qrc
  "${RECREATE_ICNS}"
)
target_link_libraries(RECreate PRIVATE recreate_core Qt6::Widgets)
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
set_tests_properties(test_generator PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# With Lua installed: load the Lua files of a project with elements and check that they agree with each other
find_program(RECREATE_LUA NAMES lua lua5.4 lua5.3)
if(RECREATE_LUA)
  add_test(NAME check_elements_lua
    COMMAND sh -c "rm -rf elements-out && mkdir elements-out && RECREATE_DUMP_DIR=elements-out \"$<TARGET_FILE:test_generator>\" elementsGolden >/dev/null && \"${RECREATE_LUA}\" \"${CMAKE_CURRENT_SOURCE_DIR}/tests/check_project.lua\" elements-out/com.acmeaudio.TestDev-plugin"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
  set_tests_properties(check_elements_lua PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
