cmake_minimum_required(VERSION 4.1)
project(hot_plug_usb)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_PREFIX_PATH /home/pkyle/libraries/install)

find_package(hidapi REQUIRED NO_DEFAULT_PATH PATHS /home/pkyle/libraries/install)
find_package(PkgConfig REQUIRED)
pkg_check_modules(UDEV REQUIRED libudev)
add_executable(hot_plug_usb main.cpp)
target_compile_options(hot_plug_usb PRIVATE -fsanitize=address -g -fno-omit-frame-pointer)
target_link_libraries(hot_plug_usb PRIVATE hidapi::hidapi -fsanitize=address ${UDEV_LIBRARIES})
target_include_directories(hot_plug_usb
        PRIVATE /home/pkyle/libraries/install/include ${UDEV_INXCLUDE_DIRS})
