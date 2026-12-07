cmake_minimum_required(VERSION 3.15)
# The bundled GLFW and Assimp binaries are 32-bit MSVC libraries. A fresh
# Visual Studio build otherwise defaults to the architecture of the host.
if(CMAKE_GENERATOR MATCHES "^Visual Studio" AND NOT CMAKE_GENERATOR_PLATFORM
   AND NOT CMAKE_TOOLCHAIN_FILE AND NOT DEFINED ENV{CMAKE_TOOLCHAIN_FILE})
    set(CMAKE_TOOLCHAIN_FILE "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Win32.cmake")
endif()
project(HEARTH-AND-HARVEST LANGUAGES C CXX)

if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "The bundled GLFW and Assimp libraries require a Win32 MSVC target. Configure a fresh build directory with Visual Studio and -A Win32.")
endif()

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

# Data-only persistence/query API: tools and agents can link this without OpenGL.
set(WORLD_DATA_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/src/persistence/WorldSerializer.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/persistence/WorldStore.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/persistence/WorldQuery.cpp")
add_library(WorldData STATIC ${WORLD_DATA_SOURCES})
target_include_directories(WorldData PUBLIC src dep)

# SQLite (amalgamation in dep/sqlite) for the villagers' memories: saves/village.db.
add_library(VillageSQLite STATIC "${CMAKE_CURRENT_SOURCE_DIR}/dep/sqlite/sqlite3.c")
target_compile_definitions(VillageSQLite PUBLIC SQLITE_ENABLE_FTS5 SQLITE_THREADSAFE=1 SQLITE_OMIT_LOAD_EXTENSION SQLITE_DQS=0)
target_include_directories(VillageSQLite PUBLIC dep)

# The villagers' mind without the game: village.db access and the llama-server client.
set(VILLAGE_MIND_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/src/ai/VillageDB.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/ai/LlmClient.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/ai/Prompt.cpp")
add_library(VillageMind STATIC ${VILLAGE_MIND_SOURCES})
target_include_directories(VillageMind PUBLIC src dep)
target_link_libraries(VillageMind PUBLIC VillageSQLite winhttp)

# Console check: talks to the model and exercises village.db (build/bin/Debug/ai-check.exe, run from build).
add_executable(ai-check tools/ai_check.cpp)
target_link_libraries(ai-check PRIVATE VillageMind)
set_target_properties(ai-check PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c")
file(GLOB_RECURSE HEADERS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h" "${CMAKE_CURRENT_SOURCE_DIR}/src/*.hpp")
list(REMOVE_ITEM SOURCES ${MODEL_RUNTIME_SOURCES} ${WORLD_DATA_SOURCES} ${VILLAGE_MIND_SOURCES})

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
target_link_libraries(GameRuntime PUBLIC ModelRuntime WorldData VillageMind)
target_link_libraries(${PROJECT_NAME} PRIVATE GameRuntime)

# Copy Assimp DLL to output directory
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/dep/Assimp/bin/Release/assimp-vc143-mt.dll"
        $<TARGET_FILE_DIR:${PROJECT_NAME}>
)

# Offscreen pictures of the play HUD with sample data (build/bin/Debug/hud-preview.exe, run from build).
# It builds the HUD's own sources (not the whole game), so it works while the game is mid-change.
add_executable(hud-preview tools/hud_preview.cpp src/ui/GameHUD.cpp src/ui/HudArt.cpp src/ui/UiPainter.cpp src/ui/UiInput.cpp)
target_include_directories(hud-preview PRIVATE src src/vendor dep dep/glfw/include dep/glew/include)
target_link_libraries(hud-preview PRIVATE ModelRuntime)
set_target_properties(hud-preview PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# Runs the village headless for a while and saves pictures (build/bin/Debug/village-shot.exe <script>, run from build).
add_executable(village-shot tools/village_shot.cpp)
target_link_libraries(village-shot PRIVATE GameRuntime)
set_target_properties(village-shot PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# Set output directories
set_target_properties(${PROJECT_NAME} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

if(MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 4)  # Only for 32-bit MSVC builds
    # Disable SAFESEH
    target_link_options(ModelRuntime INTERFACE "/SAFESEH:NO")
endif()
