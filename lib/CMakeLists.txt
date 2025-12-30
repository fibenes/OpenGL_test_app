add_library(quaternion_algebra
    quaternion_algebra.cpp
)

target_include_directories(quaternion_algebra
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
)
