# MIMXRT1060-EVK Board Support Package
# Standalone build - no external SDK dependencies
cmake_minimum_required(VERSION 3.10)

# Cross-compilation settings
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)

# Project
project(mimxrt1060-evk-bsp C ASM)

# Toolchain
set(CMAKE_C_COMPILER arm-none-eabi-gcc)
set(CMAKE_ASM_COMPILER arm-none-eabi-gcc)
set(CMAKE_OBJCOPY arm-none-eabi-objcopy)
set(CMAKE_SIZE arm-none-eabi-size)

# Build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE flexspi_nor_debug)
endif()

set(EXECUTABLE_NAME mimxrt1060-evk-demo)

# Directories
set(BSP_ROOT ${CMAKE_CURRENT_SOURCE_DIR})
set(DEVICE_DIR ${BSP_ROOT}/device)
set(BOARD_DIR ${BSP_ROOT}/board)
set(APP_DIR ${BSP_ROOT}/app)
set(CMSIS_DIR ${BSP_ROOT}/CMSIS)
set(COMPONENTS_DIR ${BSP_ROOT}/components)

# CPU flags for Cortex-M7 with FPU
set(CPU_FLAGS "-mcpu=cortex-m7 -mfloat-abi=hard -mfpu=fpv5-d16 -mthumb")

# Common flags
set(COMMON_FLAGS "${CPU_FLAGS} -Wall -fno-common -ffunction-sections -fdata-sections -fno-builtin")

# Debug/Release flags
if(CMAKE_BUILD_TYPE MATCHES "debug")
    set(COMMON_FLAGS "${COMMON_FLAGS} -g -O0 -DDEBUG")
else()
    set(COMMON_FLAGS "${COMMON_FLAGS} -Os -DNDEBUG")
endif()

# XIP boot configuration
if(CMAKE_BUILD_TYPE MATCHES "flexspi_nor")
    set(COMMON_FLAGS "${COMMON_FLAGS} -DXIP_EXTERNAL_FLASH=1 -DXIP_BOOT_HEADER_ENABLE=1")
    set(LINKER_SCRIPT ${DEVICE_DIR}/gcc/MIMXRT1062xxxxx_flexspi_nor.ld)
elseif(CMAKE_BUILD_TYPE MATCHES "sdram")
    set(COMMON_FLAGS "${COMMON_FLAGS} -DXIP_EXTERNAL_FLASH=0")
    set(LINKER_SCRIPT ${DEVICE_DIR}/gcc/MIMXRT1062xxxxx_sdram.ld)
else()
    set(COMMON_FLAGS "${COMMON_FLAGS} -DXIP_EXTERNAL_FLASH=0")
    set(LINKER_SCRIPT ${DEVICE_DIR}/gcc/MIMXRT1062xxxxx_ram.ld)
endif()

# Device definitions
set(COMMON_FLAGS "${COMMON_FLAGS} -DCPU_MIMXRT1062DVL6A -DCPU_MIMXRT1062DVL6A_cm7")
set(COMMON_FLAGS "${COMMON_FLAGS} -DSERIAL_PORT_TYPE_UART=1")
set(COMMON_FLAGS "${COMMON_FLAGS} -DSDK_DEBUGCONSOLE=1 -D__MCUXPRESSO")

set(CMAKE_C_FLAGS "${COMMON_FLAGS} -std=gnu99")
set(CMAKE_ASM_FLAGS "${COMMON_FLAGS} -x assembler-with-cpp")

# Linker flags
set(CMAKE_EXE_LINKER_FLAGS "${CPU_FLAGS} -T${LINKER_SCRIPT} --specs=nano.specs --specs=nosys.specs -Wl,--gc-sections -Wl,-Map=output.map -Wl,--print-memory-usage")

# Include directories
include_directories(
    ${CMSIS_DIR}/Include
    ${DEVICE_DIR}
    ${DEVICE_DIR}/drivers
    ${DEVICE_DIR}/utilities
    ${DEVICE_DIR}/utilities/debug_console_lite
    ${DEVICE_DIR}/utilities/str
    ${BOARD_DIR}
    ${BOARD_DIR}/xip
    ${APP_DIR}
    ${COMPONENTS_DIR}/codec/wm8960
    ${COMPONENTS_DIR}/codec/i2c
    ${COMPONENTS_DIR}/uart
    ${COMPONENTS_DIR}/lists
    ${COMPONENTS_DIR}/i2c
)

# Source files - Device
set(DEVICE_SOURCES
    ${DEVICE_DIR}/system_MIMXRT1062.c
    ${DEVICE_DIR}/gcc/startup_MIMXRT1062.S
    ${DEVICE_DIR}/drivers/fsl_clock.c
    ${DEVICE_DIR}/drivers/fsl_common.c
    ${DEVICE_DIR}/drivers/fsl_common_arm.c
    ${DEVICE_DIR}/drivers/fsl_gpio.c
    ${DEVICE_DIR}/drivers/fsl_lpuart.c
    ${DEVICE_DIR}/drivers/fsl_semc.c
    ${DEVICE_DIR}/drivers/fsl_gpt.c
    ${DEVICE_DIR}/drivers/fsl_cache.c
    ${DEVICE_DIR}/drivers/fsl_sai.c
    ${DEVICE_DIR}/drivers/fsl_sai_edma.c
    ${DEVICE_DIR}/drivers/fsl_edma.c
    ${DEVICE_DIR}/drivers/fsl_dmamux.c
    ${DEVICE_DIR}/drivers/fsl_lpi2c.c
    ${DEVICE_DIR}/xip/fsl_flexspi_nor_boot.c
    ${DEVICE_DIR}/utilities/fsl_sbrk.c
    ${DEVICE_DIR}/utilities/fsl_syscall_stub.c
    ${DEVICE_DIR}/utilities/fsl_memcpy.S
    ${DEVICE_DIR}/utilities/debug_console_lite/fsl_debug_console.c
    ${DEVICE_DIR}/utilities/debug_console_lite/fsl_assert.c
    ${DEVICE_DIR}/utilities/str/fsl_str.c
)

# Source files - Board
set(BOARD_SOURCES
    ${BOARD_DIR}/board.c
    ${BOARD_DIR}/clock_config.c
    ${BOARD_DIR}/pin_mux.c
    ${BOARD_DIR}/dcd.c
    ${BOARD_DIR}/xip/evkmimxrt1060_flexspi_nor_config.c
)

# Source files - Components
set(COMPONENT_SOURCES
    ${COMPONENTS_DIR}/uart/fsl_adapter_lpuart.c
    ${COMPONENTS_DIR}/lists/fsl_component_generic_list.c
    ${COMPONENTS_DIR}/codec/wm8960/fsl_wm8960.c
    ${COMPONENTS_DIR}/codec/i2c/fsl_codec_i2c.c
    ${COMPONENTS_DIR}/i2c/fsl_adapter_lpi2c.c
)

# Source files - Application
set(APP_SOURCES
    ${APP_DIR}/main.c
    ${APP_DIR}/audio_driver.c
    ${APP_DIR}/audio_test_tones.c
)

# Executable
add_executable(${EXECUTABLE_NAME}.elf
    ${DEVICE_SOURCES}
    ${BOARD_SOURCES}
    ${COMPONENT_SOURCES}
    ${APP_SOURCES}
)

# Link libraries
target_link_libraries(${EXECUTABLE_NAME}.elf
    -lm -lc -lgcc -lnosys
)

# Post-build: generate binary and hex
add_custom_command(TARGET ${EXECUTABLE_NAME}.elf POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary ${EXECUTABLE_NAME}.elf ${EXECUTABLE_NAME}.bin
    COMMAND ${CMAKE_OBJCOPY} -O ihex ${EXECUTABLE_NAME}.elf ${EXECUTABLE_NAME}.hex
    COMMAND ${CMAKE_SIZE} ${EXECUTABLE_NAME}.elf
    COMMENT "Generating binary and hex files"
)

# Flash target using LinkServer
add_custom_target(flash
    COMMAND /usr/local/LinkServer_25.6.131/LinkServer flash "MIMXRT1062xxxxA:MIMXRT1060-EVKB" load ${CMAKE_CURRENT_BINARY_DIR}/${EXECUTABLE_NAME}.elf
    DEPENDS ${EXECUTABLE_NAME}.elf
    COMMENT "Flashing ${EXECUTABLE_NAME}.elf to board..."
)

# Clean target
set_property(TARGET ${EXECUTABLE_NAME}.elf APPEND PROPERTY
    ADDITIONAL_CLEAN_FILES output.map ${EXECUTABLE_NAME}.bin ${EXECUTABLE_NAME}.hex
)
