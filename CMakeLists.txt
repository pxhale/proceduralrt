cmake_minimum_required(VERSION 3.16)
project(ProceduralRT LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(SDL2 REQUIRED)
find_package(GLEW REQUIRED)
find_package(OpenGL REQUIRED)

set(SOURCES
    src/main.cpp
    src/Engine.cpp
    src/Renderer.cpp
    src/Scene.cpp
    src/Player.cpp
    src/PerlinNoise.cpp
)

set(HEADERS
    src/Engine.h
    src/Renderer.h
    src/Scene.h
    src/Player.h
    src/PerlinNoise.h
)

add_executable(ProceduralRT ${SOURCES} ${HEADERS})

target_include_directories(doom3ray PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${SDL2_INCLUDE_DIRS}
    ${GLEW_INCLUDE_DIRS}
    ${OPENGL_INCLUDE_DIR}
)

if(TARGET SDL2::SDL2)
    target_link_libraries(doom3ray PRIVATE SDL2::SDL2)
else()
    target_include_directories(doom3ray PRIVATE ${SDL2_INCLUDE_DIRS})
    target_link_libraries(doom3ray PRIVATE ${SDL2_LIBRARIES})
endif()

if(TARGET GLEW::GLEW)
    target_link_libraries(doom3ray PRIVATE GLEW::GLEW)
else()
    target_include_directories(doom3ray PRIVATE ${GLEW_INCLUDE_DIRS})
    target_link_libraries(doom3ray PRIVATE ${GLEW_LIBRARIES})
endif()

if(TARGET OpenGL::GL)
    target_link_libraries(doom3ray PRIVATE OpenGL::GL)
else()
    target_link_libraries(doom3ray PRIVATE ${OPENGL_gl_LIBRARY})
endif()

target_compile_options(doom3ray PRIVATE -Wall -Wextra -Wno-unused-parameter)
