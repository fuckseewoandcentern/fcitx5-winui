cmake_minimum_required(VERSION 3.24)
project(WeaselFluentNative LANGUAGES CXX)

if(NOT MSVC)
    message(FATAL_ERROR "Native TIP components require MSVC")
endif()

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "x64 only")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_compile_definitions(UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00)
add_compile_options(/W4 /permissive- /EHsc /utf-8)

include(FetchContent)
set(BUILD_SHARED_LIBS OFF)
FetchContent_Declare(
    minhook
    GIT_REPOSITORY https://github.com/TsudaKageyu/minhook.git
    GIT_TAG v1.3.4
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(minhook)

add_library(weasel_shared STATIC
    shared/PipeName.cpp
    shared/Protocol.h
)
target_include_directories(weasel_shared PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/shared)

add_library(WeaselFluent.Tip SHARED
    tip/dllmain.cpp
    tip/text_service.cpp
    tip/text_service.h
    tip/ime_server.cpp
    tip/ime_server.h
    tip/register.cpp
    tip/ipc_client.cpp
    tip/ipc_client.h
    tip/tip.def
)
target_include_directories(WeaselFluent.Tip PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tip)
target_link_libraries(WeaselFluent.Tip PRIVATE weasel_shared ole32 oleaut32 uuid user32 advapi32)

add_library(WeaselFluent.Tip3 SHARED
    tip3/dllmain.cpp
    tip3/core_text.cpp
    tip3/core_text.h
    tip3/ipc_client.cpp
    tip3/probe.cpp
    tip3/hooks.cpp
    tip3/touch_keyboard.cpp
    tip3/tip3.def
)
target_include_directories(WeaselFluent.Tip3 PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/tip3
    ${CMAKE_CURRENT_SOURCE_DIR}/shared
)
target_link_libraries(WeaselFluent.Tip3 PRIVATE
    weasel_shared
    minhook
    ole32
    oleaut32
    runtimeobject
    user32
    advapi32
    dbghelp
    urlmon
    psapi
)

add_executable(WeaselFluent.Probe
    probe/main.cpp
    tip3/probe.cpp
)
target_include_directories(WeaselFluent.Probe PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/tip3
    ${CMAKE_CURRENT_SOURCE_DIR}/shared
)
target_link_libraries(WeaselFluent.Probe PRIVATE weasel_shared dbghelp ole32 advapi32 version urlmon)

set_target_properties(WeaselFluent.Tip WeaselFluent.Tip3 WeaselFluent.Probe PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib"
)
foreach(cfg DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(WeaselFluent.Tip WeaselFluent.Tip3 WeaselFluent.Probe PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_${cfg} "${CMAKE_BINARY_DIR}/bin"
        LIBRARY_OUTPUT_DIRECTORY_${cfg} "${CMAKE_BINARY_DIR}/bin"
    )
endforeach()
