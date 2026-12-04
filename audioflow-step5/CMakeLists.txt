cmake_minimum_required(VERSION 3.20)
project(AudioFlow LANGUAGES CXX)

add_executable(audioflow engine/main.cpp engine/wasapi/loopback.cpp)
target_compile_features(audioflow PRIVATE cxx_std_20)
target_link_libraries(audioflow PRIVATE ole32 uuid)
