/* Обёртка хостовой сборки (см. tests/sim/app.c): dump_profile.c лежит
 * в simintech-scenario/tests — вне дерева tests/, иначе CMake строит
 * объектный путь с кириллицей и каталог не создаётся. */
#include "../../simintech-scenario/tests/dump_profile.c"
