# The real update code in an emulator, against the latest real release on GitHub. Run by tests/live.sh.
cmake_minimum_required(VERSION 3.16)
set(PROJECT_VER "0.0.1") # older than any release
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(live)
