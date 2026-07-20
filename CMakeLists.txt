cmake_minimum_required(VERSION 3.10)
project(MilitaryStrategyApp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED sdl2)

include_directories(${SDL2_INCLUDE_DIRS})
link_directories(${SDL2_LIBRARY_DIRS})
add_definitions(${SDL2_CFLAGS_OTHER})

file(GLOB SRC_FILES src/*.cpp)
add_executable(military_app ${SRC_FILES})
target_include_directories(military_app PRIVATE src)
target_link_libraries(military_app ${SDL2_LIBRARIES})

if(APPLE)
  add_custom_target(package_mac ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/MyGame.app/Contents/MacOS"
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:military_app> "${CMAKE_BINARY_DIR}/MyGame.app/Contents/MacOS/military_app"
    COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/Contents/Info.plist "${CMAKE_BINARY_DIR}/MyGame.app/Contents/Info.plist"
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
    COMMENT "Creating simple MyGame.app bundle in build directory"
  )
endif()
