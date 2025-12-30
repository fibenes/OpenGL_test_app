set(PROJECT_TITLE "OpenGL_test")

cmake_minimum_required(VERSION 3.20)
project(${PROJECT_TITLE} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(glfw3 CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(OpenGL REQUIRED)

file(GLOB_RECURSE LIB_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/lib/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)

add_executable(${PROJECT_TITLE}
    src/main.cpp
    ${LIB_SOURCES}
)

target_include_directories(${PROJECT_TITLE} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/app
    ${CMAKE_CURRENT_SOURCE_DIR}/src/render
    ${CMAKE_CURRENT_SOURCE_DIR}/lib
)

target_link_libraries(${PROJECT_TITLE} PRIVATE
    glfw
    glm::glm
    OpenGL::GL
)

if(APPLE)
    target_link_libraries(${PROJECT_TITLE} PRIVATE
        "-framework Cocoa"
    )
endif()
