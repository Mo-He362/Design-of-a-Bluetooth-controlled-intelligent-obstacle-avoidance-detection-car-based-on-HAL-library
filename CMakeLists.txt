# Set the minimum version of CMake that can be used
cmake_minimum_required(VERSION 3.20)

# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)
set(CMAKE_C_COMPILER_FORCED TRUE)
set(CMAKE_CXX_COMPILER_FORCED TRUE)

# Set target definition variables required by the toolchain file
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/target.cmake)

# Set the toolchain file for cross-compilation
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/gcc-arm-none-eabi.cmake)

# Project definition
project(stm32_control)

# Enable CMake support for ASM and C/CPP languages
enable_language(C CXX ASM)

set(PROJECT_NAME stm32_control)

# Create an executable object type
add_executable(${PROJECT_NAME})

# Include additional CMake files for flags, components, and files
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/flags.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/components.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/files.cmake)

# Add sources to executable/library
target_sources(${PROJECT_NAME} PRIVATE
  # ---------------------------------------------------------------------------
  # Application modules used by this project (main.c + startup + sysmem/syscall
  # are already listed in cmake/files.cmake)
  # ---------------------------------------------------------------------------
  ${CMAKE_CURRENT_SOURCE_DIR}/Src/mpu6050.c
  ${CMAKE_CURRENT_SOURCE_DIR}/Src/attitude.c
  ${CMAKE_CURRENT_SOURCE_DIR}/Src/joystick.c
  ${CMAKE_CURRENT_SOURCE_DIR}/Src/buttons.c
  ${CMAKE_CURRENT_SOURCE_DIR}/Src/controls.c
  ${CMAKE_CURRENT_SOURCE_DIR}/Src/uart_link.c
  ${CMAKE_CURRENT_SOURCE_DIR}/Src/toast.c
  ${CMAKE_CURRENT_SOURCE_DIR}/Src/ssd1306.c
  ${CMAKE_CURRENT_SOURCE_DIR}/Src/ssd1306_font.c
  ${CMAKE_CURRENT_SOURCE_DIR}/Src/stm32f1xx_hal_msp.c
  ${CMAKE_CURRENT_SOURCE_DIR}/Src/stm32f1xx_it.c
  ${CMAKE_CURRENT_SOURCE_DIR}/Src/system_stm32f1xx.c

  # ---------------------------------------------------------------------------
  # STM32F1 HAL modules (only the ones this application needs, plus the DMA
  # module referenced by the I2C driver)
  # ---------------------------------------------------------------------------
  ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal.c
  ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_adc.c
  ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_adc_ex.c
  ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_cortex.c
  ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_dma.c
  ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_exti.c
  ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_flash.c
  ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_flash_ex.c
  ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_gpio.c
  ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_gpio_ex.c
  ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_i2c.c
  ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_pwr.c
  ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_rcc.c
  ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_rcc_ex.c
  ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_uart.c
)

# Add include directories
target_include_directories(${PROJECT_NAME} PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/Inc
  ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32F1xx_HAL_Driver/Inc
  ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32F1xx_HAL_Driver/Inc/Legacy
  ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/CMSIS/Device/ST/STM32F1xx/Include
  ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/CMSIS/Include
)

# Compiler options
target_compile_options(${PROJECT_NAME} PRIVATE
  # User defined compiler options
)

# Add additional defined symbols
target_compile_definitions(${PROJECT_NAME} PRIVATE
  USE_HAL_DRIVER
  STM32F103xB
)

# Linker options
target_link_options(${PROJECT_NAME} PRIVATE 
  # User defined linker options
)

# Add additional linker search directories
target_link_directories(${PROJECT_NAME} PRIVATE
  # Add additional linker search directories here
)

# Add additional linker libraries
target_link_libraries(${PROJECT_NAME} PRIVATE
  # 数学库：互补滤波用到 atan2f / sqrtf。
  # 注意：flags.cmake 里的 -lm 出现在目标文件之前，链接器搜不到后面的
  # 未定义符号，所以这里再显式加一次（CMake 会把它放在目标文件之后）。
  m
)

# -----------------------------------------------------------------------------
# Post build: produce .hex and .bin next to the .elf (handy for ST-Link /
# STM32CubeProgrammer) and print the memory usage.
# -----------------------------------------------------------------------------
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
  COMMAND ${CMAKE_OBJCOPY} -O ihex
          $<TARGET_FILE:${PROJECT_NAME}>
          $<TARGET_FILE_DIR:${PROJECT_NAME}>/${PROJECT_NAME}.hex
  COMMAND ${CMAKE_OBJCOPY} -O binary
          $<TARGET_FILE:${PROJECT_NAME}>
          $<TARGET_FILE_DIR:${PROJECT_NAME}>/${PROJECT_NAME}.bin
  COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${PROJECT_NAME}>
  COMMENT "Generating ${PROJECT_NAME}.hex / ${PROJECT_NAME}.bin"
)

# -----------------------------------------------------------------------------
# Optional `flash` target using STM32CubeProgrammer's CLI over SWD.
# Configure with:  cmake --preset Debug -DSTM32_PROGRAMMER_CLI=C:/path/to/STM32_Programmer_CLI.exe
# -----------------------------------------------------------------------------
if(NOT STM32_PROGRAMMER_CLI)
  file(GLOB STM32_PROGRAMMER_GUESS
       "$ENV{LOCALAPPDATA}/stm32cube/bundles/programmer/*/bin/STM32_Programmer_CLI.exe"
       "C:/Program Files/STMicroelectronics/STM32Cube/STM32CubeProgrammer/bin/STM32_Programmer_CLI.exe")
  list(GET STM32_PROGRAMMER_GUESS 0 STM32_PROGRAMMER_GUESS_FIRST)
  if(STM32_PROGRAMMER_GUESS_FIRST)
    set(STM32_PROGRAMMER_CLI "${STM32_PROGRAMMER_GUESS_FIRST}" CACHE FILEPATH
        "STM32CubeProgrammer command line tool")
  endif()
endif()

if(STM32_PROGRAMMER_CLI)
  add_custom_target(flash
    COMMAND "${STM32_PROGRAMMER_CLI}" -c port=SWD reset=UR
            -w $<TARGET_FILE_DIR:${PROJECT_NAME}>/${PROJECT_NAME}.hex -v -rst
    DEPENDS ${PROJECT_NAME}
    COMMENT "Flashing ${PROJECT_NAME}.hex over SWD (ST-Link)"
    VERBATIM)
else()
  message(STATUS "STM32_Programmer_CLI not found: 'flash' target disabled "
                 "(use STM32CubeIDE/STM32CubeProgrammer/OpenOCD instead)")
endif()
