cmake_minimum_required(VERSION 3.21)
project(LocalEmu LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickControls2 Multimedia OpenGL)
qt_standard_project_setup()

# SDL3, for gamepads. Downloaded and built the first time, as a static library
include(FetchContent)
set(SDL_SHARED OFF)
set(SDL_STATIC ON)
set(SDL_TEST_LIBRARY OFF)
FetchContent_Declare(SDL3
    URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
    URL_HASH SHA256=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(SDL3)

qt_add_executable(localemu src/main.cpp)

qt_add_qml_module(localemu
	URI LocalEmu
	VERSION 1.0
	RESOURCE_PREFIX /
	QML_FILES qml/Main.qml qml/InputSettingsDialog.qml qml/LibraryView.qml qml/StateSettingsDialog.qml
              qml/FastForwardDialog.qml qml/ToggleSwitch.qml
	SOURCES src/EmulatorView.h src/EmulatorView.cpp
            src/HwContext.h src/HwContext.cpp
            src/TimeStretcher.h src/TimeStretcher.cpp
            src/Gamepad.h src/Gamepad.cpp
            src/InputSettings.h src/InputSettings.cpp
            src/Library.h src/Library.cpp
)

# The picture copy and the sound stretching do a lot of work:
# optimize them even in Debug builds
set_source_files_properties(src/HwContext.cpp src/TimeStretcher.cpp PROPERTIES
    COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:GNU,Clang>:-O2>")

target_include_directories(localemu PRIVATE src third_party)
target_link_libraries(localemu PRIVATE Qt6::Quick Qt6::QuickControls2 Qt6::Multimedia Qt6::OpenGL SDL3::SDL3-static)
set_target_properties(localemu PROPERTIES WIN32_EXECUTABLE ON)
