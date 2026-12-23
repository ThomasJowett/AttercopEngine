file(GLOB_RECURSE ENGINE_FILES
    src/AI/*.cpp
    src/Animation/*.cpp
    src/Asset/*.cpp
    src/Core/*.cpp
    src/Events/*.cpp
    src/Input/*.cpp
    src/Logging/*.cpp
    src/Math/*.cpp
    src/Migration/*.cpp
    src/Particles/*.cpp
    src/Physics/*.cpp
    src/Reflection/*.cpp
    src/Platform/Null/*.cpp
    src/Platform/OpenGL/*.cpp
    src/Platform/WebGPU/*.cpp
    src/Renderer/*.cpp
    src/Scene/*.cpp
    src/Scripting/*.cpp
    src/Utilities/*.cpp
    src/*.h
    src/*.hpp
    src/ImGui/ImGuiBuildGlfw.cpp
    src/ImGui/ImGuiManager.cpp
    src/ImGui/ImGuiUtilities.cpp
)

if (EMSCRIPTEN)
    file(GLOB_RECURSE ENGINE_WEB_FILES src/Platform/Web/*.cpp)
    list(APPEND ENGINE_FILES ${ENGINE_WEB_FILES})
endif()

add_library(Engine ${ENGINE_FILES})
# PUBLIC, as engine headers change with DEBUG
target_compile_definitions(Engine PUBLIC $<$<CONFIG:DEBUG>:DEBUG> $<$<CONFIG:DEBUG>:ENABLE_ASSERTS>)
attercop_target_warnings(Engine)

group_files_by_directory("ENGINE_FILES")

target_link_libraries(Engine PRIVATE
                      ${OpenGL_LIBRARY}
                      glfw
                      glad
                      imgui
                      tinyxml2
                      lua
                      box2d
                      msdf-atlas-gen
                      miniaudio
                      miniz
                      stb
                      webgpu
                      glfw3webgpu
                      )

target_link_libraries(Engine PUBLIC miniz)

target_compile_definitions(Engine PRIVATE GLFW_INCLUDE_NONE)

target_compile_definitions(Engine PUBLIC UNICODE _UNICODE)
# ImGui's ImVec2 and ImVec4 operators everywhere, empty like the vendor files' own #define
target_compile_definitions(Engine PUBLIC "IMGUI_DEFINE_MATH_OPERATORS=")
# sol2 type checks in every build; PUBLIC so all targets share one sol configuration
target_compile_definitions(Engine PUBLIC SOL_ALL_SAFETIES_ON=1)

if (MSVC)
    target_compile_options(Engine PRIVATE "/bigobj" "/utf-8")
endif ()

# Windows: the WebGPU DLL loads on first use, so OpenGL runs without it
if (MSVC AND WGPU_RUNTIME_LIB MATCHES "\\.dll$")
    get_filename_component(webgpuDll "${WGPU_RUNTIME_LIB}" NAME)
    target_link_options(Engine INTERFACE "/DELAYLOAD:${webgpuDll}")
    target_link_libraries(Engine INTERFACE delayimp)
    target_compile_definitions(Engine PRIVATE ATTERCOP_WEBGPU_DLL="${webgpuDll}")
endif ()

if(XCODE)
    set_target_properties(Engine PROPERTIES
        XCODE_GENERATE_SCHEME ON
        XCODE_SCHEME_ENABLE_GPU_FRAME_CAPTURE_MODE "Metal")
endif()

target_include_directories(Engine PUBLIC src)
target_include_directories(Engine SYSTEM PUBLIC
                            vendor
                            vendor/GLFW/include
                            vendor/GLFW/deps
                            vendor/GLAD/include
                            vendor/spdlog/include
                            vendor/box2d/include
                            vendor/lua
                            vendor/imgui
                            vendor/stb
                            vendor/simpleini
                            vendor/EnTT
                            vendor/msdf-atlas-gen/msdf-atlas-gen
                            vendor/msdf-atlas-gen/msdfgen
                            vendor/sol/include
        )

target_precompile_headers(Engine PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/stdafx.h)

option(ATTERCOP_ENABLE_PROFILING "Enable profiling with Tracy" OFF)

if(ATTERCOP_ENABLE_PROFILING)
    target_compile_definitions(Engine PUBLIC ATCP_ENABLE_TRACY)
    target_include_directories(Engine PUBLIC "${CMAKE_SOURCE_DIR}/Engine/vendor/tracy/public/tracy")
    target_link_libraries(Engine PUBLIC Tracy::TracyClient)
    message("enabling profiling")
endif()