cmake_minimum_required(VERSION 3.22)

#
# This file is generated only once,
# and is not re-generated if converter is called multiple times.
#
# User is free to modify the file as much as necessary
#

# Setup compiler settings
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

#added start
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
#added end 

# Define the build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

# Set the project name
set(CMAKE_PROJECT_NAME bus-test)

# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Core project settings
project(${CMAKE_PROJECT_NAME} LANGUAGES C CXX ASM)  #added 
message("Build type: " ${CMAKE_BUILD_TYPE})

# Enable CMake support for ASM, C, CPP languages



# Create an executable object type
add_executable(${CMAKE_PROJECT_NAME})

# Add STM32CubeMX generated sources
add_subdirectory(cmake/stm32cubemx)

# Link directories setup
target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined library search paths
)

#new addtions
# app and drivers live under Software/ but cli.py still builds from Electrical/config
set(SW_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../../Software")

file(GLOB_RECURSE BUSTEST_SOURCES CONFIGURE_DEPENDS
    "${SW_ROOT}/bus-test/src/*.c"
)

file(GLOB_RECURSE DRIVER_SOURCES CONFIGURE_DEPENDS
    "${SW_ROOT}/common/drivers/i2c/src/*.c"
    "${SW_ROOT}/common/drivers/spi/src/*.c"
    "${SW_ROOT}/common/drivers/bmi323/src/*.c"
)

target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    ${BUSTEST_SOURCES}
    ${DRIVER_SOURCES}
)

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    "${SW_ROOT}/bus-test/include"
    "${SW_ROOT}/common/drivers/i2c/include"
    "${SW_ROOT}/common/drivers/spi/include"
    "${SW_ROOT}/common/drivers/bmi323/include"
)
#end of new addtions

# Add project symbols (macros)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined symbols
)



# Remove wrong libob.a library dependency when using cpp files
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

# Add linked libraries
target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx

    # Add user defined libraries
)
