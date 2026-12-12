cmake_minimum_required(VERSION 3.24)

project(MagSenseStudioNative VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(MSVC)
    add_compile_options(/W4 /permissive- /utf-8 /EHsc /wd4127 /wd5054)
endif()

find_package(Qt6 6.5 REQUIRED COMPONENTS
    Core
    Gui
    Qml
    Quick
    QuickControls2
    Test
)
if(NOT ANDROID)
    find_package(Qt6 6.5 REQUIRED COMPONENTS SerialPort)
endif()

include(FetchContent)
FetchContent_Declare(
    eigen
    URL https://gitlab.com/libeigen/eigen/-/archive/3.4.0/eigen-3.4.0.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(EIGEN_BUILD_DOC OFF CACHE BOOL "" FORCE)
set(EIGEN_BUILD_PKGCONFIG OFF CACHE BOOL "" FORCE)
set(EIGEN_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(eigen)

# 1. Pure C++20 scientific core (no Qt UI dependencies)
add_library(magsense_core STATIC
    src/core/ProtocolV2.cpp
    src/core/Calibration.cpp
    src/core/SpatialField.cpp
)
target_include_directories(magsense_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(magsense_core PUBLIC
    Eigen3::Eigen
)

# 2. HAL, Recording, Application Controller, and Visualization library
add_library(magsense_studio_lib STATIC
    src/hal/IDataSource.hpp
    src/hal/SimulationDataSource.hpp
    src/hal/SimulationDataSource.cpp
    src/hal/AndroidUsbHost.hpp
    src/hal/AndroidUsbHost.cpp
    src/hal/UsbDataSource.hpp
    src/hal/UsbDataSource.cpp
    src/recording/SessionRecorder.cpp
    src/app/StudioController.hpp
    src/app/StudioController.cpp
    src/visualization/MagneticCameraItem.hpp
    src/visualization/MagneticCameraItem.cpp
    src/visualization/Field3DItem.hpp
    src/visualization/Field3DItem.cpp
    src/visualization/CompassItem.hpp
    src/visualization/CompassItem.cpp
    src/visualization/RenderUtils.hpp
    qml.qrc
)
target_link_libraries(magsense_studio_lib PUBLIC
    magsense_core
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
)
if(NOT ANDROID)
    target_link_libraries(magsense_studio_lib PUBLIC Qt6::SerialPort)
endif()

# 3. Native Application (Desktop Windows / Android APK)
if(ANDROID)
    qt_add_executable(magsense_studio
        MANUAL_FINALIZATION
        src/main.cpp
    )
    set_target_properties(magsense_studio PROPERTIES
        QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android"
        QT_ANDROID_MIN_SDK_VERSION 26
        QT_ANDROID_TARGET_SDK_VERSION 35
    )
    target_link_libraries(magsense_studio PRIVATE
        magsense_studio_lib
    )
    qt_finalize_executable(magsense_studio)
else()
    qt_add_executable(magsense_studio
        src/main.cpp
        $<$<BOOL:${WIN32}>:cmake/app_icon.rc>
    )
    set_target_properties(magsense_studio PROPERTIES
        WIN32_EXECUTABLE TRUE
    )
    target_link_libraries(magsense_studio PRIVATE
        magsense_studio_lib
    )
endif()

# 4. Automated CTest Validation & Integration Suites (Desktop host)
if(NOT ANDROID)
    enable_testing()

    add_executable(magsense_core_tests
        tests/test_core_algorithms.cpp
    )
    target_link_libraries(magsense_core_tests PRIVATE magsense_core)
    add_test(NAME MagSenseCoreAlgorithmTests COMMAND magsense_core_tests)

    add_executable(magsense_pipeline_tests
        tests/test_simulation_pipeline.cpp
    )
    target_link_libraries(magsense_pipeline_tests PRIVATE magsense_studio_lib)
    add_test(NAME MagSensePipelineAndQmlTests COMMAND magsense_pipeline_tests)
    set_tests_properties(MagSensePipelineAndQmlTests PROPERTIES TIMEOUT 30)

    add_executable(magsense_cross_check
        tests/cross_check_cli.cpp
    )
    target_link_libraries(magsense_cross_check PRIVATE magsense_core)
endif()
