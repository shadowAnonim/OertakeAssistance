# Add sources to executable/library
target_sources(${PROJECT_NAME} PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/Src/syscall.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/Src/sysmem.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/Src/main.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/Src/stm32f4xx_it.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/Src/stm32f4xx_hal_msp.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/Src/startup_stm32f407xx.S"

    # Приложение (этап S2) и конвейер (этап S6): чистый C, без HAL.
    "${CMAKE_CURRENT_SOURCE_DIR}/app/app.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/app_automaton.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/app_input.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/app_log.c"

    # BSP (этап S2): единственное место с HAL, реализация для цели.
    "${CMAKE_CURRENT_SOURCE_DIR}/bsp/bsp_gpio_hal.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/bsp/bsp_tim_hal.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/bsp/bsp_uart_hal.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/bsp/bsp_can_hal.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/bsp/bsp_spi_hal.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/bsp/bsp_pulse_hal.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/bsp/bsp_iwdg_hal.c"

    # Датчики (этап S3): чистый C, без HAL, те же файлы собираются на хосте.
    "${CMAKE_CURRENT_SOURCE_DIR}/sensors/lws_can.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sensors/smi700.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sensors/df11.c"

    # Ядро алгоритма (этап S5): эталонная модель, ПИД, пороги.
    "${CMAKE_CURRENT_SOURCE_DIR}/algo/model.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/algo/pid.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/algo/thresholds.c"

    # Конвейер шага 10 мс (этап S6): модель + ПИД + режимы/уровни.
    "${CMAKE_CURRENT_SOURCE_DIR}/algo/chain.c"
)

# Источник данных для эмуляции (этап S6): при OA_DATA_SOURCE=csv прошивка
# берёт по строке CSV-профиля (OA_PROFILE_CSV) на каждый шаг 10 мс вместо
# CAN/SPI. Нужно там, где шин нет: Renode (модель CAN не инициализируется)
# и стенд без автомобиля. На железе - sensors.
if(OA_DATA_SOURCE STREQUAL "csv")
    find_program(OA_PYTHON NAMES python3 python py)
    if(NOT OA_PYTHON)
        message(FATAL_ERROR "OA_DATA_SOURCE=csv требует Python 3 для генерации таблицы профиля")
    endif()

    get_filename_component(OA_PROFILE_CSV_ABS "${OA_PROFILE_CSV}" ABSOLUTE
        BASE_DIR "${CMAKE_SOURCE_DIR}")
    if(NOT EXISTS "${OA_PROFILE_CSV_ABS}")
        message(FATAL_ERROR "Файл профиля OA_PROFILE_CSV не найден: ${OA_PROFILE_CSV_ABS}")
    endif()
    message(STATUS "Профиль эмуляции (OA_PROFILE_CSV): ${OA_PROFILE_CSV_ABS}")

    set(OA_PROFILE_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
    set(OA_PROFILE_C "${OA_PROFILE_DIR}/oa_profile.c")
    set(OA_PROFILE_H "${OA_PROFILE_DIR}/oa_profile.h")

    add_custom_command(
        OUTPUT "${OA_PROFILE_C}" "${OA_PROFILE_H}"
        COMMAND "${OA_PYTHON}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_profile_c.py"
                "${OA_PROFILE_CSV_ABS}"
                "${OA_PROFILE_C}" "${OA_PROFILE_H}"
        DEPENDS "${OA_PROFILE_CSV_ABS}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_profile_c.py"
        COMMENT "Генерация таблицы профиля (OA_DATA_SOURCE=csv)"
        VERBATIM)

    target_sources(${PROJECT_NAME} PRIVATE "${OA_PROFILE_C}")
    target_include_directories(${PROJECT_NAME} PRIVATE "${OA_PROFILE_DIR}")
    target_compile_definitions(${PROJECT_NAME} PRIVATE OA_DATA_SOURCE_CSV)
endif()

configure_file("${CMAKE_CURRENT_SOURCE_DIR}/stm32f407xg_flash.ld" "${CMAKE_CURRENT_BINARY_DIR}" COPYONLY)

set_target_properties(${PROJECT_NAME} PROPERTIES LINK_DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/stm32f407xg_flash.ld")
