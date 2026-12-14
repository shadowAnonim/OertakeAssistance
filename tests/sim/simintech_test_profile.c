/* Обёртка хостовой сборки (см. tests/sim/app.c): test_simintech_profile.c
 * лежит в simintech-scenario/tests — вне дерева tests/, иначе CMake строит
 * объектный путь с кириллицей и каталог не создаётся. */
#include "../../simintech-scenario/tests/test_simintech_profile.c"
