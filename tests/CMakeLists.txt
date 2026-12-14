# Хостовые тесты прошивки РСОА (уровни L1/L2).
#
# Собираются обычным gcc, без ARM-тулчейна и без HAL:
#   cmake -S tests -B build/host -G Ninja -DCMAKE_BUILD_TYPE=Debug
#   cmake --build build/host
#   ctest --test-dir build/host --output-on-failure
#
# В сборку входят:
#   * app/app.c        - приложение (чистый C);
#   * bsp/*_sim.c      - подменные реализации интерфейсов (виртуальное время,
#                        подстановка кадров, захват вывода UART);
#   * algo/, sensors/  - подключаются автоматически, когда появятся (S3, S5).

cmake_minimum_required(VERSION 3.20)

project(oa_host_tests LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

enable_testing()

set(OA_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")

# Прошивка для хоста: то же приложение, другие реализации интерфейсов.
# Источники подключаются через обёртки tests/sim/ - см. комментарий в tests/sim/app.c.
add_library(fw_sim STATIC
    "${CMAKE_CURRENT_SOURCE_DIR}/sim/app.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sim/bsp_gpio_sim.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sim/bsp_tim_sim.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sim/bsp_uart_sim.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sim/bsp_can_sim.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sim/bsp_spi_sim.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sim/bsp_pulse_sim.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sim/bsp_iwdg_sim.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sim/sensors_lws_can.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sim/sensors_smi700.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sim/sensors_df11.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sim/algo_model.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sim/algo_pid.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sim/algo_thresholds.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sim/algo_chain.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sim/app_automaton.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sim/app_log.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sim/app_input.c"
)

target_include_directories(fw_sim PUBLIC
    "${OA_ROOT}/interfaces"
    "${OA_ROOT}/bsp"
    "${OA_ROOT}/app"
    "${OA_ROOT}/sensors"
    "${OA_ROOT}/algo"
)

target_compile_options(fw_sim PRIVATE -Wall -Wextra -Wpedantic)

# Модули algo/ и sensors/ появятся на этапах S3/S5 и также подключаются
# через обёртки в tests/sim/ (внешние исходники CMake здесь не принимает).

# Тест окружения (S1).
add_executable(test_env test_env.c)
target_compile_options(test_env PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME env_compiler COMMAND test_env)

# Сквозной тест каркаса (S2): 100 тактов по 10 мс и все интерфейсы.
add_executable(test_s2_pipeline test_s2_pipeline.c)
target_link_libraries(test_s2_pipeline PRIVATE fw_sim)
target_compile_options(test_s2_pipeline PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME s2_pipeline COMMAND test_s2_pipeline)

# Граница слоёв: algo/ и sensors/ не включают HAL и заголовки STM32.
add_test(NAME layer_isolation
    COMMAND ${CMAKE_COMMAND}
        -DOA_ROOT=${OA_ROOT}
        -P "${CMAKE_CURRENT_SOURCE_DIR}/check_isolation.cmake")

# Разбор кадров LWS (S3): кадры по datasheet Bosch Motorsport.
add_executable(test_lws_parse test_lws_parse.c)
target_link_libraries(test_lws_parse PRIVATE fw_sim)
target_compile_options(test_lws_parse PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME lws_parse COMMAND test_lws_parse)

# Разбор кадра SMI700 (S3): формат PROVISIONAL.
add_executable(test_smi700_parse test_smi700_parse.c)
target_link_libraries(test_smi700_parse PRIVATE fw_sim)
target_compile_options(test_smi700_parse PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME smi700_parse COMMAND test_smi700_parse)

# Пересчёт импульсов DF11 (S3).
add_executable(test_df11 test_df11.c)
target_link_libraries(test_df11 PRIVATE fw_sim)
target_compile_options(test_df11 PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME df11 COMMAND test_df11)

# Синтетический профиль сценария 30 с (S3): данные передаются путём.
add_executable(test_scenario_csv test_scenario_csv.c)
target_compile_options(test_scenario_csv PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME scenario_csv
    COMMAND test_scenario_csv
        "${CMAKE_CURRENT_SOURCE_DIR}/data/scenario_30s.csv")

# Ядро алгоритма (S5): эталонная модель, ПИД, пороги и уровни.
add_executable(test_model test_model.c)
target_link_libraries(test_model PRIVATE fw_sim)
target_compile_options(test_model PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME model COMMAND test_model)

add_executable(test_pid test_pid.c)
target_link_libraries(test_pid PRIVATE fw_sim)
target_compile_options(test_pid PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME pid COMMAND test_pid)

add_executable(test_thresholds test_thresholds.c)
target_link_libraries(test_thresholds PRIVATE fw_sim)
target_compile_options(test_thresholds PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME thresholds COMMAND test_thresholds)

# Согласованность r_эт с профилем сценария (S5, без ФНЧ 0,3 с).
add_executable(test_profile_model test_profile_model.c)
target_link_libraries(test_profile_model PRIVATE fw_sim)
target_compile_options(test_profile_model PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME profile_model
    COMMAND test_profile_model
        "${CMAKE_CURRENT_SOURCE_DIR}/data/scenario_30s.csv")

# Сборка звеньев в конвейер шага 10 мс (S6).
add_executable(test_chain test_chain.c)
target_link_libraries(test_chain PRIVATE fw_sim)
target_compile_options(test_chain PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME chain COMMAND test_chain)

# Автомат состояний и длительности сценария (S6).
add_executable(test_automaton test_automaton.c)
target_link_libraries(test_automaton PRIVATE fw_sim)
target_compile_options(test_automaton PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME automaton COMMAND test_automaton)

# Конвейер в главном цикле и строка журнала (S6, L2).
add_executable(test_app_log test_app_log.c)
target_link_libraries(test_app_log PRIVATE fw_sim)
target_compile_options(test_app_log PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME app_log COMMAND test_app_log)

# Канал скорости DF11 на пути датчиков (S8, L2): импульсы -> скорость.
add_executable(test_df11_input test_df11_input.c)
target_link_libraries(test_df11_input PRIVATE fw_sim)
target_compile_options(test_df11_input PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME df11_input COMMAND test_df11_input)

# SIL-прогон профиля 30 с через автомат (S6, L2).
add_executable(test_sil_profile test_sil_profile.c)
target_link_libraries(test_sil_profile PRIVATE fw_sim)
target_compile_options(test_sil_profile PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME sil_profile
    COMMAND test_sil_profile
        "${CMAKE_CURRENT_SOURCE_DIR}/data/scenario_30s.csv")

# Оракул ПИД: наша D-составляющая против TDisPID модели (S6, L2).
add_executable(test_pid_oracle test_pid_oracle.c)
target_link_libraries(test_pid_oracle PRIVATE fw_sim)
target_compile_options(test_pid_oracle PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME pid_oracle
    COMMAND test_pid_oracle
        "${CMAKE_CURRENT_SOURCE_DIR}/data/scenario_30s.csv")

# Дамп сигналов конвейера по профилю (S10): не тест, инструмент для графиков.
# Материалы сценария SimInTech — в папке simintech-scenario/; исходники
# подключаются через обёртки tests/sim/ (см. комментарий в tests/sim/app.c).
add_executable(dump_profile
    "${CMAKE_CURRENT_SOURCE_DIR}/sim/simintech_dump_profile.c")
target_link_libraries(dump_profile PRIVATE fw_sim)
target_compile_options(dump_profile PRIVATE -Wall -Wextra -Wpedantic)

# Сценарий SimInTech (S10): автомат и установившиеся r_эт/e против модели.
add_executable(test_simintech_profile
    "${CMAKE_CURRENT_SOURCE_DIR}/sim/simintech_test_profile.c")
target_link_libraries(test_simintech_profile PRIVATE fw_sim)
target_compile_options(test_simintech_profile PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME simintech_profile
    COMMAND test_simintech_profile
        "${OA_ROOT}/simintech-scenario/data/scenario_simintech.csv")


