cmake_minimum_required(VERSION 3.16)
set(EXTRA_COMPONENT_DIRS "../../components/rover_camera" "../../components/rover_wifi")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(rover_camera_test)
