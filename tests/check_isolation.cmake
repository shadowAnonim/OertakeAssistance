# Проверка архитектурной границы:
# файлы algo/, sensors/ и app/ не должны включать HAL или заголовки STM32,
# иначе их нельзя собрать и проверить на хосте.
#
# Запуск: cmake -DOA_ROOT=<корень репозитория> -P check_isolation.cmake

if(NOT DEFINED OA_ROOT)
    message(FATAL_ERROR "Не задан OA_ROOT")
endif()

set(violations "")

foreach(module_dir algo sensors app)
    if(EXISTS "${OA_ROOT}/${module_dir}")
        file(GLOB_RECURSE module_files
             "${OA_ROOT}/${module_dir}/*.c"
             "${OA_ROOT}/${module_dir}/*.h")
        list(LENGTH module_files file_count)
        message(STATUS "${module_dir}: проверено файлов ${file_count}")

        foreach(file_path ${module_files})
            file(STRINGS "${file_path}" hal_lines REGEX "[sS]tm32[fF]4")
            if(hal_lines)
                string(APPEND violations "\n  ${file_path}: ${hal_lines}")
            endif()
        endforeach()
    else()
        message(STATUS "${module_dir}: каталога нет (появится на следующем этапе)")
    endif()
endforeach()

if(violations)
    message(FATAL_ERROR "HAL/STM32 в слоях algo/sensors:${violations}")
endif()

message(STATUS "layer isolation ok")
