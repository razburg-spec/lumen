# Signed-licence unit test: cmake -S test/licence -B build-licence && cmake --build build-licence && build-licence/LicenceTest
cmake_minimum_required(VERSION 3.22)
project(LicenceTest LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
add_executable(LicenceTest LicenceTest.cpp ../../shared/rba/Licence.cpp)
target_include_directories(LicenceTest PRIVATE ../../shared)
