cmake_minimum_required(VERSION 3.28)
project(geodesk LANGUAGES CXX)

# Build the library without the upstream project's test and benchmark downloads.
file(GLOB_RECURSE sources "geodesk/src/*.cpp")
add_library(geodesk STATIC ${sources})
set_target_properties(geodesk PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON)
target_include_directories(geodesk PRIVATE geodesk/include geodesk/src gtl/include)
target_compile_definitions(geodesk PRIVATE NDEBUG)
target_compile_options(geodesk PRIVATE -include exception -O2)

install(TARGETS geodesk ARCHIVE DESTINATION lib)
# GeoDesk's public collection headers expose GTL templates.
install(DIRECTORY geodesk/include/ gtl/include/ DESTINATION include)
