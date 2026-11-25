cmake_minimum_required(VERSION 3.20)

# Toolchain configuration for ARM Cortex-M33
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)

set(TOOLCHAIN_PREFIX arm-none-eabi-)
find_program(CMAKE_C_COMPILER ${TOOLCHAIN_PREFIX}gcc REQUIRED)
find_program(CMAKE_CXX_COMPILER ${TOOLCHAIN_PREFIX}g++ REQUIRED)
find_program(CMAKE_ASM_COMPILER ${TOOLCHAIN_PREFIX}gcc REQUIRED)
find_program(CMAKE_OBJCOPY ${TOOLCHAIN_PREFIX}objcopy REQUIRED)
find_program(CMAKE_OBJDUMP ${TOOLCHAIN_PREFIX}objdump REQUIRED)
find_program(CMAKE_SIZE ${TOOLCHAIN_PREFIX}size REQUIRED)

set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

project(GiS_ELSFP C ASM)

# Target configuration
set(TARGET_NAME GiS_ELSFP)
set(LINKER_SCRIPT ${CMAKE_CURRENT_SOURCE_DIR}/STM32H533RETX_FLASH.ld)

# Cortex-M33 Compiler and Linker Flags
set(CPU_FLAGS "-mcpu=cortex-m33 -mfpu=fpv5-sp-d16 -mfloat-abi=hard -mthumb")

set(CMAKE_C_FLAGS "${CPU_FLAGS} -Wall -Wextra -fdata-sections -ffunction-sections -O2 -g3")
set(CMAKE_ASM_FLAGS "${CPU_FLAGS} -x assembler-with-cpp")
set(CMAKE_EXE_LINKER_FLAGS "${CPU_FLAGS} -T${LINKER_SCRIPT} --specs=nano.specs --specs=nosys.specs -Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/${TARGET_NAME}.map,--gc-sections -lc -lm")

# Compile definitions
add_compile_definitions(
    STM32H533xx
    USE_HAL_DRIVER
    USE_NUCLEO_64
)

# Generate version header before compilation
execute_process(
    COMMAND /bin/sh ${CMAKE_CURRENT_SOURCE_DIR}/scripts/gen_version.sh
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
)

# Source files collection
file(GLOB_RECURSE CORE_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/Core/Src/*.c
)

# Mock Physical Simulation Option
option(ENABLE_MOCK_SIM "Enable dynamic physical simulation mock task" OFF)

if(ENABLE_MOCK_SIM)
    message(STATUS ">> Mock Physical Simulation: ENABLED")
    add_compile_definitions(CONFIG_ENABLE_MOCK_SIM=1)
    file(GLOB_RECURSE APP_SOURCES
        ${CMAKE_CURRENT_SOURCE_DIR}/App/*.c
    )
    # Exclude production LaserAPC and ThermalTEC tasks for link-time mock replacement
    list(FILTER APP_SOURCES EXCLUDE REGEX ".*/App/Task/LaserAPC/laser_task\\.c$")
    list(FILTER APP_SOURCES EXCLUDE REGEX ".*/App/Task/ThermalTEC/thermal_task\\.c$")
else()
    message(STATUS ">> Mock Physical Simulation: DISABLED (Production Mode)")
    file(GLOB_RECURSE APP_SOURCES
        ${CMAKE_CURRENT_SOURCE_DIR}/App/*.c
    )
    # Exclude mock tasks from production build
    list(FILTER APP_SOURCES EXCLUDE REGEX ".*/App/Task/Mock/.*\\.c$")
endif()

file(GLOB_RECURSE HAL_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32H5xx_HAL_Driver/Src/*.c
)

file(GLOB_RECURSE BSP_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/BSP/STM32H5xx_Nucleo/*.c
)

set(STARTUP_SRC ${CMAKE_CURRENT_SOURCE_DIR}/Core/Startup/startup_stm32h533retx.s)

# FreeRTOS Sources
set(FREERTOS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/Middlewares/Third_Party/FreeRTOS/Source)
set(FREERTOS_SOURCES
    ${FREERTOS_DIR}/croutine.c
    ${FREERTOS_DIR}/event_groups.c
    ${FREERTOS_DIR}/list.c
    ${FREERTOS_DIR}/queue.c
    ${FREERTOS_DIR}/stream_buffer.c
    ${FREERTOS_DIR}/tasks.c
    ${FREERTOS_DIR}/timers.c
    ${FREERTOS_DIR}/CMSIS_RTOS_V2/cmsis_os2.c
    ${FREERTOS_DIR}/portable/MemMang/heap_4.c
    ${FREERTOS_DIR}/portable/GCC/ARM_CM33_NTZ/non_secure/port.c
    ${FREERTOS_DIR}/portable/GCC/ARM_CM33_NTZ/non_secure/portasm.c
)

set(ALL_SOURCES
    ${STARTUP_SRC}
    ${CORE_SOURCES}
    ${APP_SOURCES}
    ${HAL_SOURCES}
    ${BSP_SOURCES}
    ${FREERTOS_SOURCES}
)

# Include directories
set(INCLUDE_DIRS
    ${CMAKE_CURRENT_SOURCE_DIR}/Core/Inc
    ${CMAKE_CURRENT_SOURCE_DIR}/App/Common
    ${CMAKE_CURRENT_SOURCE_DIR}/App/Devices
    ${CMAKE_CURRENT_SOURCE_DIR}/App/Platform/Inc
    ${CMAKE_CURRENT_SOURCE_DIR}/App/Services/Communication
    ${CMAKE_CURRENT_SOURCE_DIR}/App/Services/SharedData
    ${CMAKE_CURRENT_SOURCE_DIR}/App/Task
    ${CMAKE_CURRENT_SOURCE_DIR}/App/Task/Cmd
    ${CMAKE_CURRENT_SOURCE_DIR}/App/Task/HostManagement
    ${CMAKE_CURRENT_SOURCE_DIR}/App/Task/LaserAPC
    ${CMAKE_CURRENT_SOURCE_DIR}/App/Task/MSM
    ${CMAKE_CURRENT_SOURCE_DIR}/App/Task/Safety
    ${CMAKE_CURRENT_SOURCE_DIR}/App/Task/Storage
    ${CMAKE_CURRENT_SOURCE_DIR}/App/Task/Supervision
    ${CMAKE_CURRENT_SOURCE_DIR}/App/Task/ThermalTEC
    ${CMAKE_CURRENT_SOURCE_DIR}/App/Task/Mock
    ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32H5xx_HAL_Driver/Inc
    ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32H5xx_HAL_Driver/Inc/Legacy
    ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/CMSIS/Device/ST/STM32H5xx/Include
    ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/CMSIS/Include
    ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/BSP/STM32H5xx_Nucleo
    ${FREERTOS_DIR}/include
    ${FREERTOS_DIR}/CMSIS_RTOS_V2
    ${FREERTOS_DIR}/portable/GCC/ARM_CM33_NTZ/non_secure
    ${CMAKE_CURRENT_SOURCE_DIR}/Middlewares/Third_Party/CMSIS/RTOS2/Include
)

# Executable target
add_executable(${TARGET_NAME} ${ALL_SOURCES})

target_include_directories(${TARGET_NAME} PRIVATE ${INCLUDE_DIRS})

# Post-build: generate binary, hex, and output size
add_custom_command(TARGET ${TARGET_NAME} POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${TARGET_NAME}> ${CMAKE_CURRENT_BINARY_DIR}/${TARGET_NAME}.bin
    COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:${TARGET_NAME}> ${CMAKE_CURRENT_BINARY_DIR}/${TARGET_NAME}.hex
    COMMAND ${CMAKE_SIZE} --format=berkeley $<TARGET_FILE:${TARGET_NAME}>
    COMMENT "Building ${TARGET_NAME}.bin and ${TARGET_NAME}.hex"
)

# Flashing target via pyocd
add_custom_target(flash
    COMMAND pyocd flash -t stm32h533retx ${CMAKE_CURRENT_BINARY_DIR}/${TARGET_NAME}.bin
    COMMAND pyocd reset -t stm32h533retx
    DEPENDS ${TARGET_NAME}
    COMMENT "Flashing firmware to STM32H533RETx via pyocd..."
)
