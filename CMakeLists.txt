cmake_minimum_required(VERSION 3.20)
project(ACC VERSION 0.3.0 LANGUAGES CXX)
option(ACC_BUILD_TESTS "Build ACC tests" ON)
option(ACC_WARNINGS_AS_ERRORS "Treat warnings as errors" OFF)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
find_package(CURL REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
add_executable(acc
  src/main.cpp src/cli.cpp src/config.cpp src/process.cpp
  src/project.cpp src/agent.cpp src/util.cpp)
target_include_directories(acc PRIVATE include)
target_link_libraries(acc PRIVATE CURL::libcurl nlohmann_json::nlohmann_json)
target_compile_options(acc PRIVATE -Wall -Wextra -Wpedantic)
if(ACC_WARNINGS_AS_ERRORS)
  target_compile_options(acc PRIVATE -Werror)
endif()
install(TARGETS acc RUNTIME DESTINATION bin)
if(ACC_BUILD_TESTS)
  enable_testing()
  add_executable(acc_unit_tests
    tests/unit_tests.cpp src/cli.cpp src/config.cpp src/process.cpp
    src/project.cpp src/agent.cpp src/util.cpp)
  target_include_directories(acc_unit_tests PRIVATE include)
  target_link_libraries(acc_unit_tests PRIVATE CURL::libcurl nlohmann_json::nlohmann_json)
  target_compile_options(acc_unit_tests PRIVATE -UNDEBUG -Wall -Wextra -Wpedantic -Werror)
  add_test(NAME acc_unit_tests COMMAND acc_unit_tests)

  find_package(Python3 COMPONENTS Interpreter QUIET)
  if(Python3_Interpreter_FOUND)
    add_test(NAME acc_mock_agent_integration
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/mock_agent_integration.py $<TARGET_FILE:acc>)
    add_test(NAME acc_build_mode_integration
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/build_mode_integration.py $<TARGET_FILE:acc>)
  endif()
endif()
