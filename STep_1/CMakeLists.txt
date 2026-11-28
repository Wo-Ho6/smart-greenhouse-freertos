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


# Define the build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

# Set the project name
set(CMAKE_PROJECT_NAME STep_1)

# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Core project settings
project(${CMAKE_PROJECT_NAME})
message("Build type: " ${CMAKE_BUILD_TYPE})

# Enable CMake support for ASM and C languages
enable_language(C ASM)

# Create an executable object type
add_executable(${CMAKE_PROJECT_NAME}
        Core/APP/Tasks/ScreenTask.c
        Core/BSP/aht20/aht20.h
        Core/BSP/aht20/aht20.c
        Core/BSP/key/key.c
        Core/BSP/knob/knob.c
        Core/APP/global/screen.h
        Core/APP/global/screen.c
        Core/APP/global/farmState.h
        Core/APP/global/farmState.c
        Core/BSP/pump/pump.c
        Core/BSP/rain/rain.c
        Core/BSP/soil_moisture/soil_moisture.c
        Core/BSP/oled/font.c
        Core/BSP/oled/oled.c
        Core/BSP/light/light.c
        Core/BSP/light/light_i2c.c
        Core/APP/Tasks/BeepTimer.h
        Core/APP/Tasks/BleTask.c
        Core/APP/Tasks/InputTask.c
        Core/APP/Tasks/SensorTask.c
        Core/APP/utils.h
        Core/APP/utils.c
        Core/APP/Tasks/BeepTimer.c
        Core/BSP/motor/motor.c
        Core/BSP/motor/motor.h
        Core/BSP/pg_light/pg_light.c
        Core/BSP/pg_light/pg_light.h
        Core/APP/Tasks/ControlTask.h
        Core/APP/Tasks/ControlTask.c
        Core/BSP/dht11/dht11.h
        Core/BSP/dht11/dht11.c
)

# Add STM32CubeMX generated sources
add_subdirectory(cmake/stm32cubemx)

# Link directories setup
target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined library search paths
)

# Add sources to executable
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user sources here
)

# Add include paths
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined include paths
        Core/BSP
        Core/APP
        Core/APP/Tasks
        Core/Middlewares
)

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
