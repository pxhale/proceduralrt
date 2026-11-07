cmake_minimum_required(VERSION 3.16)
project(ProceduralRT LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(SDL2 REQUIRED)
find_package(GLEW REQUIRED)
find_package(OpenGL REQUIRED)
find_package(glm REQUIRED)

set(IMGUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/external/imgui)

set(SOURCES
    src/main.cpp
    src/Engine.cpp
    src/Renderer.cpp
    src/Scene.cpp
    src/Player.cpp
    src/PerlinNoise.cpp
    src/TextureGen.cpp
    src/MapFile.cpp
    src/Editor.cpp
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdl2.cpp
    ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
)

set(HEADERS
    src/Engine.h
    src/Renderer.h
    src/Scene.h
    src/Player.h
    src/PerlinNoise.h
    src/TextureGen.h
    src/Lighting.h
    src/MapFile.h
    src/Editor.h
)

add_executable(ProceduralRT ${SOURCES} ${HEADERS})

target_include_directories(ProceduralRT PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${IMGUI_DIR}
    ${IMGUI_DIR}/backends
    ${SDL2_INCLUDE_DIRS}
    ${GLEW_INCLUDE_DIRS}
    ${OPENGL_INCLUDE_DIR}
)

if(TARGET SDL2::SDL2)
    target_link_libraries(ProceduralRT PRIVATE SDL2::SDL2)
else()
    target_include_directories(ProceduralRT PRIVATE ${SDL2_INCLUDE_DIRS})
    target_link_libraries(ProceduralRT PRIVATE ${SDL2_LIBRARIES})
endif()

if(TARGET GLEW::GLEW)
    target_link_libraries(ProceduralRT PRIVATE GLEW::GLEW)
else()
    target_include_directories(ProceduralRT PRIVATE ${GLEW_INCLUDE_DIRS})
    target_link_libraries(ProceduralRT PRIVATE ${GLEW_LIBRARIES})
endif()

if(TARGET OpenGL::GL)
    target_link_libraries(ProceduralRT PRIVATE OpenGL::GL)
else()
    target_link_libraries(ProceduralRT PRIVATE ${OPENGL_gl_LIBRARY})
endif()

target_compile_options(ProceduralRT PRIVATE -Wall -Wextra -Wno-unused-parameter)

if(TARGET glm::glm)
    target_link_libraries(ProceduralRT PRIVATE glm::glm)
endif()
