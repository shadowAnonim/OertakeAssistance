*** Settings ***
Suite Setup                   Renode Suite Setup
Suite Teardown                Renode Suite Teardown
Test Teardown                 Renode Test Teardown
Resource                      ${RENODEKEYWORDS}

*** Variables ***
${ELF}                        ${CURDIR}/../../build/Debug/OertakeAssistance.elf
${UART}                       sysbus.usart1

*** Test Cases ***
Firmware Boots And Sends Heartbeat
    [Documentation]           Прошивка доходит до main, печатает BOOT и HB.
    ...                       HB доказывает, что SysTick 1 кГц и HAL_GetTick работают.
    Execute Command           using sysbus
    Execute Command           mach create "oa_smoke"
    Execute Command           machine LoadPlatformDescription @platforms/boards/stm32f4_discovery.repl
    Execute Command           sysbus LoadELF @${ELF}
    Create Terminal Tester    ${UART}
    Start Emulation
    Wait For Line On Uart     BOOT    timeout=60
    Wait For Line On Uart     HB      timeout=60

Firmware Runs 100 Hz Steps
    [Documentation]           Каркас S2: интерфейсы поднялись, шаг 10 мс идёт,
    ...                       каждая секунда отмечается строкой CYC в журнале.
    Execute Command           using sysbus
    Execute Command           mach create "oa_steps"
    Execute Command           machine LoadPlatformDescription @platforms/boards/stm32f4_discovery.repl
    Execute Command           sysbus LoadELF @${ELF}
    Create Terminal Tester    ${UART}
    Start Emulation
    Wait For Line On Uart     IF uart=ok time=ok    timeout=60
    Wait For Line On Uart     CYC 1 t=1000 ms       timeout=120

