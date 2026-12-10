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

# External dependencies
include(FetchContent)

if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

# JSON serialization
FetchContent_Declare(
    nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
)

FetchContent_MakeAvailable(nlohmann_json)

# Approximate nearest-neighbor indexing
set(HNSWLIB_EXAMPLES OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    hnswlib
    GIT_REPOSITORY https://github.com/nmslib/hnswlib.git
    GIT_TAG v0.8.0
    GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(hnswlib)

# Database core library
find_package(OpenSSL REQUIRED COMPONENTS Crypto)
add_library(pokedb_core STATIC
    src/StorageManager.cpp src/MetadataCatalog.cpp src/BPlusTree.cpp src/VectorIndex.cpp src/QueryParser.cpp src/QueryPlanner.cpp
    src/QueryEngine.cpp
)
target_include_directories(pokedb_core PUBLIC ${PROJECT_SOURCE_DIR}/headers)
target_include_directories(pokedb_core SYSTEM PRIVATE $<TARGET_PROPERTY:hnswlib::hnswlib,INTERFACE_INCLUDE_DIRECTORIES>)
target_link_libraries(pokedb_core PUBLIC nlohmann_json::nlohmann_json PRIVATE OpenSSL::Crypto hnswlib::hnswlib)

# Terminal interface shared by the executable and stream-based integration tests.
add_library(pokedb_cli STATIC src/Cli.cpp)
target_include_directories(pokedb_cli PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(pokedb_cli PRIVATE pokedb_core)

# Unit and integration testing
include(CTest)

if(BUILD_TESTING)
    FetchContent_Declare(
        Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG v3.8.1
        GIT_SHALLOW TRUE
    )

    FetchContent_MakeAvailable(Catch2)

    list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
    include(Catch)

    add_executable(pokedb_tests
        tests/test_cpp_environment.cpp
        tests/test_data_model.cpp
        tests/test_storage.cpp
        tests/test_metadata_catalog.cpp
        tests/test_bplustree.cpp
        tests/test_vector_index.cpp
        tests/test_query_parser.cpp
        tests/test_query_planner.cpp
        tests/test_query_engine.cpp
        tests/test_cli.cpp
    )
    target_include_directories(pokedb_tests PRIVATE ${PROJECT_SOURCE_DIR}/headers)

    target_link_libraries(pokedb_tests PRIVATE
        Catch2::Catch2WithMain
        pokedb_cli
        pokedb_core
        nlohmann_json::nlohmann_json
        hnswlib::hnswlib
    )

    catch_discover_tests(pokedb_tests)
    add_test(NAME benchmark_fixture COMMAND pokedb_benchmark --self-test)
endif()

# Database executable
add_executable(pokedb
    src/main.cpp
)

add_executable(pokedb_benchmark src/Benchmark.cpp)
target_link_libraries(pokedb_benchmark PRIVATE pokedb_core)
target_compile_definitions(pokedb_benchmark PRIVATE
    POKEDB_BENCH_BUILD="$<CONFIG>"
    POKEDB_BENCH_COMPILER="${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}"
)

add_executable(pokedb_validate_dataset src/ValidateDataset.cpp)
target_link_libraries(pokedb_validate_dataset PRIVATE pokedb_core)

target_link_libraries(pokedb PRIVATE pokedb_cli)

# Compiler warnings
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(pokedb_core PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(pokedb_cli PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(pokedb_benchmark PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(pokedb PRIVATE
        -Wall
        -Wextra
        -Wpedantic
    )
endif()
