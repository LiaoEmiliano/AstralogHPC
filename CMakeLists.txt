cmake_minimum_required(VERSION 3.10)

project(AstraLog LANGUAGES CXX)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(nlohmann_json REQUIRED)
find_package(OpenMP REQUIRED)

# Core library shared by the executable and the unit tests (excludes main.cpp).
set(CORE_SOURCES
    src/astralog.cpp
    src/astralog_data.cpp
    src/astralog_rules.cpp
    src/astralog_pipeline.cpp
    src/astralog_io.cpp
    src/astralog_input.cpp
    src/astralog_sensors.cpp
    src/astralog_system_initializer.cpp
)

add_library(astralog_core STATIC ${CORE_SOURCES})
target_include_directories(astralog_core PUBLIC include)
target_link_libraries(astralog_core PUBLIC nlohmann_json::nlohmann_json
                                           OpenMP::OpenMP_CXX)

add_executable(astralog-seq src/main.cpp)
target_link_libraries(astralog-seq PRIVATE astralog_core)

add_executable(astralog-omp src/main_omp.cpp)
target_link_libraries(astralog-omp PRIVATE astralog_core)

option(ASTRALOG_BUILD_TESTS "Build the C++ unit tests" ON)
if(ASTRALOG_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests/cpp)
endif()

find_package(Doxygen OPTIONAL_COMPONENTS dot)
if(DOXYGEN_FOUND)
  set(DOXYGEN_PROJECT_NAME        "AstraLog")
  set(DOXYGEN_OUTPUT_DIRECTORY    ${CMAKE_CURRENT_SOURCE_DIR}/docs)
  set(DOXYGEN_EXTRACT_ALL         YES)
  set(DOXYGEN_BUILTIN_STL_SUPPORT YES)
  set(DOXYGEN_GENERATE_HTML       YES)
  set(DOXYGEN_GENERATE_LATEX      NO)
  set(DOXYGEN_JAVADOC_AUTOBRIEF   YES)
  set(DOXYGEN_USE_MDFILE_AS_MAINPAGE README.md)
  doxygen_add_docs(docs
    include README.md
    COMMENT "Generating API documentation → docs/html/index.html"
  )
endif()
