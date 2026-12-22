cmake_minimum_required(VERSION 3.21)

project(AiAgentUiCpp VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(AiAgentUiCpp WIN32
  src/main.cpp
  src/http_agent_client.cpp
  src/http_agent_client.h
  src/strings.cpp
  src/strings.h
)

target_include_directories(AiAgentUiCpp PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_definitions(AiAgentUiCpp PRIVATE
  UNICODE
  _UNICODE
  WIN32_LEAN_AND_MEAN
  NOMINMAX
)

target_link_libraries(AiAgentUiCpp PRIVATE
  winhttp
  windowsapp
  ole32
  comctl32
)

if(MSVC)
  target_compile_options(AiAgentUiCpp PRIVATE /utf-8 /permissive-)
endif()

include(CTest)
if(BUILD_TESTING)
  add_executable(protocol_test tests/protocol.cpp src/strings.cpp)
  target_include_directories(protocol_test PRIVATE src)
  target_link_libraries(protocol_test PRIVATE windowsapp)
  if(MSVC)
    target_compile_options(protocol_test PRIVATE /utf-8 /permissive-)
  endif()
  add_test(NAME chat_protocol COMMAND protocol_test)
endif()
