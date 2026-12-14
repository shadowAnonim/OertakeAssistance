/**
  ******************************************************************************
  * @file    test_env.c
  * @brief   Проверка хостового окружения тестов (этап S1).
  ******************************************************************************
  * Тест фиксирует в протоколе, каким компилятором и по какому стандарту C
  * собраны хостовые тесты прошивки РСОА.
  ******************************************************************************
  */

#include <stdio.h>

int main(void)
{
  printf("host compiler : %s\n", __VERSION__);
  printf("C standard    : %ld\n", (long)__STDC_VERSION__);
  printf("sizes         : float=%u double=%u\n",
         (unsigned)sizeof(float), (unsigned)sizeof(double));

  /* Тесты уровня L1 должны считать теми же типами, что и прошивка. */
  if (sizeof(float) != 4U)
  {
    printf("FAIL: sizeof(float) != 4\n");
    return 1;
  }

  if (sizeof(double) != 8U)
  {
    printf("FAIL: sizeof(double) != 8\n");
    return 2;
  }

  printf("env ok\n");
  return 0;
}
