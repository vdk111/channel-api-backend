# Require CMake version 3.20 or newer.
cmake_minimum_required(VERSION 3.20)

# Define the new project name.
project(channel_backup1 LANGUAGES CXX)

# Use C++23 for the OnnetJsonParser integration.
set(CMAKE_CXX_STANDARD 23)

# Require the selected C++ standard.
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Disable compiler-specific C++ extensions.
set(CMAKE_CXX_EXTENSIONS OFF)

# Use your existing Drogon installation.
set(Drogon_DIR
    "/home/vinayak/workspace/drogon-pg-install/lib64/cmake/Drogon"
    CACHE PATH "Drogon package directory"
)

# Find the Drogon package.
find_package(Drogon CONFIG REQUIRED)

# Find operating-system thread support.
find_package(Threads REQUIRED)

# Define the custom parser root directory.
set(ONNET_JSON_ROOT
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/onnet_json_parser"
)

# Define the OnnetJsonParser include directory.
set(ONNET_JSON_INCLUDE_DIR
    "${ONNET_JSON_ROOT}/include"
)

# Define the Glaze include directory.
set(GLAZE_INCLUDE_DIR
    "${ONNET_JSON_ROOT}/include/source/glaze/include"
)

# Define the OnnetJsonParser static library.
set(ONNET_JSON_LIBRARY
    "${ONNET_JSON_ROOT}/lib/libonnet_json_parser.a"
)

# Define the schema directory.
set(CHANNEL_SCHEMA_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/config/schema"
)

# Define the Swagger documentation directory.
set(OPENAPI_DOCS_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/docs"
)

# Verify that the parser header exists.
if(NOT EXISTS "${ONNET_JSON_INCLUDE_DIR}/onnet/json/json_parser.hpp")
    message(FATAL_ERROR "OnnetJsonParser header not found")
endif()

# Verify that the parser library exists.
if(NOT EXISTS "${ONNET_JSON_LIBRARY}")
    message(FATAL_ERROR "OnnetJsonParser library not found")
endif()

# Verify that the Glaze header exists.
if(NOT EXISTS "${GLAZE_INCLUDE_DIR}/glaze/glaze.hpp")
    message(FATAL_ERROR "Glaze header not found")
endif()

# Build the backend executable from all required source files.
add_executable(channel_backup1
    src/main.cpp
    src/controllers/ChannelController.cpp
    src/services/ChannelCommandService.cpp
    src/services/ChannelQueryService.cpp
    src/workers/OutboxWorker.cpp
)

# Add the project and parser include directories.
target_include_directories(channel_backup1 PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${ONNET_JSON_INCLUDE_DIR}"
    "${GLAZE_INCLUDE_DIR}"
)

# Provide the schema directory to the C++ source files.
target_compile_definitions(channel_backup1 PRIVATE
    CHANNEL_SCHEMA_DIR="${CHANNEL_SCHEMA_DIR}"
)

# Provide the documentation directory to the C++ source files.
target_compile_definitions(channel_backup1 PRIVATE
    OPENAPI_DOCS_DIR="${OPENAPI_DOCS_DIR}"
)

# Link Drogon, OnnetJsonParser and threading support.
target_link_libraries(channel_backup1 PRIVATE
    Drogon::Drogon
    "${ONNET_JSON_LIBRARY}"
    Threads::Threads
)

# Enable useful compiler warnings.
target_compile_options(channel_backup1 PRIVATE
    -Wall
    -Wextra
)

# Display the selected parser paths.
message(STATUS "OnnetJsonParser include: ${ONNET_JSON_INCLUDE_DIR}")
message(STATUS "OnnetJsonParser library: ${ONNET_JSON_LIBRARY}")
message(STATUS "Glaze include: ${GLAZE_INCLUDE_DIR}")

# Display the schema and documentation paths.
message(STATUS "Schema directory: ${CHANNEL_SCHEMA_DIR}")
message(STATUS "Documentation directory: ${OPENAPI_DOCS_DIR}")

