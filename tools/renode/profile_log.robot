*** Settings ***
Suite Setup                   Renode Suite Setup
Suite Teardown                Renode Suite Teardown
Test Teardown                 Renode Test Teardown
Resource                      ${RENODEKEYWORDS}

*** Variables ***
${ELF}                        ${CURDIR}/../../build/emu/OertakeAssistance.elf
# Логи и снапшоты Renode отключены: путь с кириллицей ломает SequencedFilePath
# в Renode 1.17.1 при повторном запуске (Mixed separators). Для отладки
# снимайте UART через tools/renode/stm32f407_profile.resc.
${SAVE_LOGS}                  False
${CREATE_SNAPSHOT_ON_FAIL}    False

*** Test Cases ***
Profile Runs Through All States
    [Documentation]           Сборка OA_DATA_SOURCE=csv: профиль 30 с на настоящем ELF.
    ...                       Проверяется последовательность INIT -> MONITOR -> TRACK ->
    ...                       SETTLE -> MONITOR, то есть конвейер и автомат работают
    ...                       не только на хосте, но и в прошивке.
    ...                       Тайминги в Renode не проверяются (SysTick отстаёт от
    ...                       модельного времени ~2,3 раза):
    ...                       моменты переходов проверяет tests/test_sil_profile.c.
    Execute Command           using sysbus
    Execute Command           mach create "oa_profile_robot"
    Execute Command           machine LoadPlatformDescription @platforms/boards/stm32f4_discovery.repl
    Execute Command           sysbus LoadELF @${ELF}
    Create Terminal Tester    sysbus.usart1
    Start Emulation
    # Образцы без "=": Robot разбирает токены вида st=TRACK как именованные
    # аргументы. "TRACK"/"SETTLE"/"MONITOR" встречаются только в поле st=.
    Wait For Line On Uart     BOOT        timeout=90
    Wait For Line On Uart     TRACK       timeout=120
    Wait For Line On Uart     SETTLE      timeout=180
    Wait For Line On Uart     MONITOR     timeout=120
