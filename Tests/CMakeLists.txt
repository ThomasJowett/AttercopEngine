file(GLOB SCENE_TEST_SOURCES
    SceneTest/*.cpp
    SceneTest/*.h
)

file(GLOB_RECURSE DATA_FILES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/Editor/data/*")

add_executable(SceneTest ${SCENE_TEST_SOURCES} ${DATA_FILES})
target_link_libraries(SceneTest PRIVATE Engine)
target_precompile_headers(SceneTest PRIVATE ${CMAKE_SOURCE_DIR}/Engine/src/stdafx.h)
attercop_target_shaders(SceneTest)
attercop_target_warnings(SceneTest)
target_copy_webgpu_binaries(SceneTest)

add_custom_command(
        TARGET SceneTest POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:SceneTest>/data"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/Editor/data"
            "$<TARGET_FILE_DIR:SceneTest>/data"
        COMMENT "Copying data folder to binary dir"
    )

if (MSVC)
    target_compile_options(SceneTest PRIVATE "/utf-8")
endif()

# Every scene in Scenes/Scenes ending in Test.scene is one test, apart from the render tests below
file(GLOB TEST_SCENES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/Scenes/Scenes/*Test.scene)
list(FILTER TEST_SCENES EXCLUDE REGEX "RenderTest\\.scene$")
foreach(scene ${TEST_SCENES})
    get_filename_component(name ${scene} NAME_WE)
    add_test(NAME ${name}
        COMMAND SceneTest --project ${CMAKE_CURRENT_SOURCE_DIR}/Scenes/Tests.proj --scene ${scene}
            --frames 6000 --timeout 30 --require-verdict --log ${CMAKE_CURRENT_BINARY_DIR}/logs/${name}.txt)
    set_tests_properties(${name} PROPERTIES TIMEOUT 60 LABELS scene)
endforeach()

# One second of falling at two physics rates, which should fall the same distance
foreach(rate 50 200)
    add_test(NAME PhysicsRate${rate}Test
        COMMAND SceneTest --project ${CMAKE_CURRENT_SOURCE_DIR}/Scenes/Tests.proj --scene ${CMAKE_CURRENT_SOURCE_DIR}/Scenes/Scenes/PhysicsRate.scene
            --steps-per-second ${rate} --frames 600 --timeout 30 --require-verdict --log ${CMAKE_CURRENT_BINARY_DIR}/logs/PhysicsRate${rate}Test.txt)
    set_tests_properties(PhysicsRate${rate}Test PROPERTIES TIMEOUT 60 LABELS scene)
endforeach()

# Every scene in Scenes/Scenes ending in RenderTest.scene is drawn on each backend and compared with the same image in Render/Golden
file(GLOB RENDER_SCENES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/Scenes/Scenes/*RenderTest.scene)
option(ATTERCOP_STRICT_RENDER_TESTS "Fail render tests on any difference from the goldens, as on the reference CI runner" OFF)
set(RENDER_STRICT)
if (ATTERCOP_STRICT_RENDER_TESTS)
    set(RENDER_STRICT --strict)
endif()
set(RENDER_APIS webgpu)
if (NOT APPLE)
    list(APPEND RENDER_APIS opengl)
endif()
foreach(api ${RENDER_APIS})
    foreach(scene ${RENDER_SCENES})
        get_filename_component(name ${scene} NAME_WE)
        add_test(NAME Render.${api}.${name}
            COMMAND SceneTest --project ${CMAKE_CURRENT_SOURCE_DIR}/Scenes/Tests.proj --scene ${scene}
                --api ${api} --size 320x180 --frames 600 --timeout 60 --require-verdict ${RENDER_STRICT}
                --golden ${CMAKE_CURRENT_SOURCE_DIR}/Render/Golden --output ${CMAKE_CURRENT_BINARY_DIR}/render/${api}
                --log ${CMAKE_CURRENT_BINARY_DIR}/logs/Render.${api}.${name}.txt)
        set_tests_properties(Render.${api}.${name} PROPERTIES TIMEOUT 120 LABELS render RESOURCE_LOCK gpu)
    endforeach()
endforeach()

# Unit tests for engine code that doesn't need a window or a scene
file(GLOB UNIT_TEST_SOURCES CONFIGURE_DEPENDS
    UnitTests/*.cpp
    UnitTests/*.h
)

add_executable(UnitTests ${UNIT_TEST_SOURCES})
# main.cpp holds doctest's implementation, compiled outside unity batches
set_source_files_properties(UnitTests/main.cpp PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)
# Silences doctest's sprintf deprecation warnings
set_source_files_properties(UnitTests/main.cpp PROPERTIES COMPILE_OPTIONS "$<IF:$<BOOL:${MSVC}>,/wd4996,-Wno-deprecated-declarations>")
target_link_libraries(UnitTests PRIVATE EditorLib)
target_precompile_headers(UnitTests PRIVATE ${CMAKE_SOURCE_DIR}/Engine/src/stdafx.h)
attercop_target_warnings(UnitTests)
target_compile_definitions(UnitTests PRIVATE ATTERCOP_SOURCE_DIR="${CMAKE_SOURCE_DIR}" DOCTEST_CONFIG_USE_STD_HEADERS)
target_copy_webgpu_binaries(UnitTests)

if (MSVC)
    target_compile_options(UnitTests PRIVATE "/bigobj" "/utf-8")
endif()

add_test(NAME UnitTests COMMAND UnitTests)
set_tests_properties(UnitTests PROPERTIES TIMEOUT 60 LABELS unit)

# Fails on a sanitizer report in the output too, since one from another thread can lose the race with the process exiting
# LeakSanitizer reads its suppressions from LeakSanitizer.supp
if (ATTERCOP_ENABLE_ASAN)
    get_property(ATTERCOP_TESTS DIRECTORY PROPERTY TESTS)
    set_tests_properties(${ATTERCOP_TESTS} PROPERTIES
        FAIL_REGULAR_EXPRESSION "ERROR: (Address|Leak)Sanitizer"
        ENVIRONMENT "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/LeakSanitizer.supp")
endif()
