cmake_minimum_required(VERSION 3.16)
project(VisionDrive LANGUAGES CXX)

add_executable(visiondrive
    src/main.cpp
    src/detector.cpp
    src/tracker.cpp
    src/lane_detector.cpp
    src/adas_analyzer.cpp
    src/video_io.cpp
    src/renderer.cpp
    src/metrics.cpp
)

target_include_directories(visiondrive PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../include
)
target_compile_features(visiondrive PRIVATE cxx_std_17)
target_compile_options(visiondrive PRIVATE -O2 -Wall -Wextra)
target_link_libraries(visiondrive PRIVATE ${CMAKE_DL_LIBS})

add_executable(classify src/classify.cpp)
target_compile_features(classify PRIVATE cxx_std_17)
target_compile_options(classify PRIVATE -O2 -Wall -Wextra)
target_link_libraries(classify PRIVATE ${CMAKE_DL_LIBS})
