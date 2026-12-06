cmake_minimum_required(VERSION 3.22)
project(openchat-client VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets WebSockets Network)

add_library(openchat_core STATIC
  src/core/Config.cpp
  src/core/Log.cpp
  src/core/Protocol.cpp
  src/core/SessionModel.cpp
)
target_include_directories(openchat_core PUBLIC src)
target_link_libraries(openchat_core PUBLIC Qt6::Core)

set(PLATFORM_SOURCES src/platform/NoopOverlay.cpp)
set(PLATFORM_LIBS)

if(APPLE)
  enable_language(OBJCXX)
  list(APPEND PLATFORM_SOURCES src/platform/MacOverlay.mm)
  list(APPEND PLATFORM_LIBS "-framework Cocoa" "-framework Carbon")
elseif(UNIX)
  find_package(LayerShellQt QUIET)
  if(LayerShellQt_FOUND)
    include(CheckCXXSourceCompiles)
    set(CMAKE_REQUIRED_LIBRARIES LayerShellQt::Interface Qt6::Gui)
    check_cxx_source_compiles("
      #include <LayerShellQt/Window>
      int main() { LayerShellQt::Window *w = nullptr; w->setWantsToBeOnActiveScreen(true); return 0; }
    " OPENCHAT_HAS_LAYERSHELL_ACTIVE_SCREEN)
    list(APPEND PLATFORM_SOURCES src/platform/LinuxLayerShell.cpp)
    list(APPEND PLATFORM_LIBS LayerShellQt::Interface)
    if(OPENCHAT_HAS_LAYERSHELL_ACTIVE_SCREEN)
      add_compile_definitions(OPENCHAT_HAS_LAYERSHELL_ACTIVE_SCREEN)
    endif()
    add_compile_definitions(OPENCHAT_HAS_LAYERSHELL)
  else()
    message(STATUS "LayerShellQt not found; building without Wayland layer-shell integration")
  endif()
endif()

add_executable(openchat
  src/main.cpp
  src/net/ChatClient.cpp
  src/ipc/IpcBridge.cpp
  src/ui/OverlayWindow.cpp
  src/ui/MessageDelegate.cpp
  src/ui/SettingsDialog.cpp
  src/ui/TrayController.cpp
  assets/assets.qrc
  ${PLATFORM_SOURCES}
)
target_link_libraries(openchat PRIVATE
  openchat_core
  Qt6::Gui
  Qt6::Widgets
  Qt6::WebSockets
  Qt6::Network
  ${PLATFORM_LIBS}
)

install(TARGETS openchat RUNTIME DESTINATION bin)
install(FILES
  assets/openchat-connected.svg
  assets/openchat-connecting.svg
  assets/openchat-disconnected.svg
  DESTINATION share/icons/hicolor/scalable/apps
)

include(CTest)
if(BUILD_TESTING)
  find_package(Qt6 REQUIRED COMPONENTS Test)
  foreach(t protocol reconnect overlay_state session_model config)
    add_executable(test_${t} test/unit/test_${t}.cpp)
    target_link_libraries(test_${t} PRIVATE openchat_core Qt6::Test)
    add_test(NAME ${t} COMMAND test_${t})
  endforeach()
  target_compile_definitions(test_protocol PRIVATE
    OPENCHAT_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/test/fixtures"
  )

  add_executable(test_ws_client test/integration/test_ws_client.cpp src/net/ChatClient.cpp)
  target_link_libraries(test_ws_client PRIVATE openchat_core Qt6::WebSockets Qt6::Network Qt6::Test)
  add_test(NAME ws_client COMMAND test_ws_client)

  add_executable(test_ipc test/unit/test_ipc.cpp src/ipc/IpcBridge.cpp)
  target_link_libraries(test_ipc PRIVATE openchat_core Qt6::Network Qt6::Test)
  add_test(NAME ipc COMMAND test_ipc)

  add_executable(test_settings_preview
    test/unit/test_settings_preview.cpp
    src/ui/SettingsDialog.cpp
    src/ui/OverlayWindow.cpp
    src/ui/MessageDelegate.cpp
    src/ui/TrayController.cpp
    src/net/ChatClient.cpp
    assets/assets.qrc
    ${PLATFORM_SOURCES}
  )
  target_link_libraries(test_settings_preview PRIVATE
    openchat_core
    Qt6::Gui
    Qt6::Widgets
    Qt6::WebSockets
    Qt6::Network
    Qt6::Test
    ${PLATFORM_LIBS}
  )
  add_test(NAME settings_preview COMMAND test_settings_preview)
endif()
