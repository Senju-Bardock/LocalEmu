cmake_minimum_required(VERSION 3.21)
project(LocalEmu LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Quick Multimedia)
qt_standard_project_setup()

qt_add_executable(localemu src/main.cpp)

qt_add_qml_module(localemu
	URI LocalEmu
	VERSION 1.0
	RESOURCE_PREFIX /
	QML_FILES qml/Main.qml
	SOURCES src/EmulatorView.h src/EmulatorView.cpp
)

target_include_directories(localemu PRIVATE src third_party)
target_link_libraries(localemu PRIVATE Qt6::Quick Qt6::Multimedia)
set_target_properties(localemu PROPERTIES WIN32_EXECUTABLE ON)
