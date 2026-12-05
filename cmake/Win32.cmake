# CMake reads the toolchain before it detects compilers or creates VS projects.
if(NOT CMAKE_GENERATOR_PLATFORM)
    set(CMAKE_GENERATOR_PLATFORM Win32 CACHE INTERNAL "Platform of the bundled libraries" FORCE)
endif()
