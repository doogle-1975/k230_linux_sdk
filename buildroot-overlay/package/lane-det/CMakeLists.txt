cmake_minimum_required(VERSION 3.16)
project(k230_lane_det LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(LANE_DET_QT "Build the Qt camera and video-file viewer" OFF)
set(opencv_components core imgproc)
if(LANE_DET_QT)
    list(APPEND opencv_components videoio)
endif()
find_package(OpenCV REQUIRED COMPONENTS ${opencv_components})
find_package(PkgConfig REQUIRED)
find_package(Threads REQUIRED)
pkg_check_modules(DISPLAY REQUIRED IMPORTED_TARGET display)
pkg_check_modules(V4L2_DRM REQUIRED IMPORTED_TARGET v4l2-drm)

add_executable(lane_det_mutiThread native.cpp isp_channels.cpp)
# The DRM overlay uses T-Head cache-maintenance instructions.
target_compile_options(lane_det_mutiThread PRIVATE -mcpu=c908v)
target_link_libraries(lane_det_mutiThread PRIVATE opencv_core opencv_imgproc
    PkgConfig::V4L2_DRM PkgConfig::DISPLAY Threads::Threads)
install(TARGETS lane_det_mutiThread RUNTIME DESTINATION bin)

if(LANE_DET_QT)
    find_package(Qt5 REQUIRED COMPONENTS Widgets)
    add_executable(qt_lane_det_mutiThread
        isp_channels.cpp qt/main.cpp qt/camera.cpp qt/imageprocessor.cpp qt/widget.cpp qt/widget.ui)
    set_target_properties(qt_lane_det_mutiThread PROPERTIES AUTOMOC ON AUTOUIC ON)
    target_link_libraries(qt_lane_det_mutiThread PRIVATE Qt5::Widgets
        opencv_core opencv_imgproc opencv_videoio)
    install(TARGETS qt_lane_det_mutiThread RUNTIME DESTINATION bin)
endif()
