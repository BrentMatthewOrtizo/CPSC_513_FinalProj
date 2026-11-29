cmake_minimum_required(VERSION 3.20)

project(PokeDB
    VERSION 0.1.0
    DESCRIPTION "A multimodal database engine for Pokemon"
    LANGUAGES CXX
)

# C++ standard
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Database executable
add_executable(pokedb
    src/main.cpp
)

# Header directory
target_include_directories(pokedb PRIVATE
    ${PROJECT_SOURCE_DIR}/headers
)

# Compiler warnings
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(pokedb PRIVATE
        -Wall
        -Wextra
        -Wpedantic
    )
endif()