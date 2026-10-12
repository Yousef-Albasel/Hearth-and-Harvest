cmake_minimum_required(VERSION 3.15)
project(HEARTH-AND-HARVEST)

if (MSVC)
    add_compile_options(/FS)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_definitions(-DGLEW_STATIC)

# Reusable rendering/animation runtime. It has no dependency on game classes.
set(MODEL_RUNTIME_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/src/Vendor/Model/Model.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/Vendor/Model/AnimationRig.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/Vendor/Shader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/Vendor/Texture.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/Vendor/Window.cpp")
add_library(ModelRuntime STATIC ${MODEL_RUNTIME_SOURCES})
target_include_directories(ModelRuntime PUBLIC src dep dep/Assimp/include dep/glew/include dep/glfw/include)

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c")
file(GLOB_RECURSE HEADERS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h" "${CMAKE_CURRENT_SOURCE_DIR}/src/*.hpp")
list(REMOVE_ITEM SOURCES ${MODEL_RUNTIME_SOURCES})

# Share the actual scene/editor implementation with the hidden-window integration checks.
list(REMOVE_ITEM SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/Application.cpp")
set_source_files_properties(src/Vendor/ImGuizmo/ImGuizmo.cpp PROPERTIES
    COMPILE_DEFINITIONS IMGUI_DEFINE_MATH_OPERATORS)
add_library(GameRuntime STATIC ${SOURCES} ${HEADERS})
add_executable(${PROJECT_NAME} src/Application.cpp)

# Include directories
target_include_directories(GameRuntime PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/engine
    ${CMAKE_CURRENT_SOURCE_DIR}/src/environment
    ${CMAKE_CURRENT_SOURCE_DIR}/src/character
    ${CMAKE_CURRENT_SOURCE_DIR}/src/vendor
    ${CMAKE_CURRENT_SOURCE_DIR}/src/vendor/imgui
    ${CMAKE_CURRENT_SOURCE_DIR}/dep/glfw/include
    ${CMAKE_CURRENT_SOURCE_DIR}/dep/glew/include
    ${CMAKE_CURRENT_SOURCE_DIR}/dep/
    ${CMAKE_CURRENT_SOURCE_DIR}/dep/Assimp/include
)

# Specify full paths to libraries
set(GLFW3_LIB "${CMAKE_CURRENT_SOURCE_DIR}/dep/glfw/lib/glfw3.lib")
set(GLEW_LIB "${CMAKE_CURRENT_SOURCE_DIR}/dep/glew/lib/Release/Win32/glew32s.lib")
set(ASSIMP_LIB "${CMAKE_CURRENT_SOURCE_DIR}/dep/Assimp/lib/Release/assimp-vc143-mt.lib")

target_link_libraries(ModelRuntime PUBLIC ${GLFW3_LIB} ${GLEW_LIB} ${ASSIMP_LIB} opengl32 User32 Gdi32 Shell32)
target_link_libraries(GameRuntime PUBLIC ModelRuntime)
target_link_libraries(${PROJECT_NAME} PRIVATE GameRuntime)

# Copy Assimp DLL to output directory
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/dep/Assimp/bin/Release/assimp-vc143-mt.dll"
        $<TARGET_FILE_DIR:${PROJECT_NAME}>
)

# Set output directories
set_target_properties(${PROJECT_NAME} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

if(MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 4)  # Only for 32-bit MSVC builds
    # Disable SAFESEH
    target_link_options(ModelRuntime INTERFACE "/SAFESEH:NO")
endif()

include(CTest)
option(HEARTH_ENABLE_GL_TESTS "Run texture upload tests using a hidden OpenGL window" OFF)
if(BUILD_TESTING)
    add_executable(EditorMathTests tests/EditorMathTests.cpp)
    target_include_directories(EditorMathTests PRIVATE src dep)
    add_test(NAME EditorViewportPicking COMMAND EditorMathTests)
    add_executable(FirstPersonControllerTests tests/FirstPersonControllerTests.cpp src/player/FirstPersonController.cpp)
    target_include_directories(FirstPersonControllerTests PRIVATE src dep)
    add_test(NAME FirstPersonMovement COMMAND FirstPersonControllerTests)
    add_executable(GenericAnimationTests tests/GenericAnimationTests.cpp)
    target_link_libraries(GenericAnimationTests PRIVATE ModelRuntime)
    add_custom_command(TARGET GenericAnimationTests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/dep/Assimp/bin/Release/assimp-vc143-mt.dll"
            $<TARGET_FILE_DIR:GenericAnimationTests>)
    add_test(NAME GenericAnimationRig COMMAND GenericAnimationTests
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/assets/generic-rig.gltf")
    add_executable(FbxAnimationTests tests/FbxAnimationTests.cpp src/character/CharacterAssets.cpp)
    target_include_directories(FbxAnimationTests PRIVATE src dep dep/Assimp/include)
    target_link_libraries(FbxAnimationTests PRIVATE ModelRuntime)
    add_custom_command(TARGET FbxAnimationTests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/dep/Assimp/bin/Release/assimp-vc143-mt.dll"
            $<TARGET_FILE_DIR:FbxAnimationTests>)
    add_test(NAME FbxWalkingAllModels COMMAND FbxAnimationTests
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/fbx/people_unity")
    if(HEARTH_ENABLE_GL_TESTS)
        add_executable(EditorSmokeTests tests/EditorSmokeTests.cpp)
        target_link_libraries(EditorSmokeTests PRIVATE GameRuntime)
        add_custom_command(TARGET EditorSmokeTests POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/dep/Assimp/bin/Release/assimp-vc143-mt.dll"
                $<TARGET_FILE_DIR:EditorSmokeTests>)
        add_test(NAME EditorWorkspace COMMAND EditorSmokeTests "${CMAKE_BINARY_DIR}/editor-workspace.bmp")
        set_tests_properties(EditorWorkspace PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/src" SKIP_RETURN_CODE 77)
        add_executable(ModelTextureTests tests/ModelTextureTests.cpp
            src/character/CharacterAssets.cpp src/character/CharacterModel.cpp)
        target_include_directories(ModelTextureTests PRIVATE src dep dep/Assimp/include dep/glew/include dep/glfw/include)
        target_link_libraries(ModelTextureTests PRIVATE ModelRuntime)
        if(MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 4)
            target_link_options(ModelTextureTests PRIVATE "/SAFESEH:NO")
        endif()
        add_custom_command(TARGET ModelTextureTests POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/dep/Assimp/bin/Release/assimp-vc143-mt.dll"
                $<TARGET_FILE_DIR:ModelTextureTests>)
        add_test(NAME ModelTexturePalette COMMAND ModelTextureTests)
        set_tests_properties(ModelTexturePalette PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/src" SKIP_RETURN_CODE 77)
    endif()
endif()
