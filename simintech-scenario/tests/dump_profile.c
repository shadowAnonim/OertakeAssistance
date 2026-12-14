/**
  ******************************************************************************
  * @file    dump_profile.c
  * @brief   Прогон CSV-профиля через конвейер и автомат с выводом сигналов (S10).
  ******************************************************************************
  * Читает профиль формата tests/data/scenario_30s.csv (первые 4 колонки:
  * t_ms, steer_deg, yaw_rate_deg_s, speed_kmh), гоняет по одному шагу 10 мс
  * через тот же код, что и прошивка (chain_step + app_automaton_step), и
  * печатает CSV наших сигналов — для наложения графиков на сигналы SimInTech:

  *   t_ms,delta_deg,r_ref_deg_s,r_meas_deg_s,e_deg_s,u_deg,state,level
  *
  * Запуск (из корня репозитория):
  *   build\host\dump_profile.exe simintech-scenario\data\scenario_simintech.csv
  ******************************************************************************
  */

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "app_automaton.h"
#include "params.h"
#include "sensor_params.h"

#define MAX_LINE_LEN 300U

int main(int argc, char **argv)
{
  FILE *handle;
  char line[MAX_LINE_LEN];
  app_automaton_t automaton;
  unsigned int rows = 0U;

  if (argc < 2)
  {
    printf("usage: dump_profile <profile.csv>\n");
    return 1;
  }

  handle = fopen(argv[1], "r");
  if (handle == NULL)
  {
    printf("FAIL: не открыт файл %s\n", argv[1]);
    return 1;
  }

  app_automaton_init(&automaton);

  printf("t_ms,delta_deg,r_ref_deg_s,r_meas_deg_s,e_deg_s,u_deg,state,level\n");

  while (fgets(line, (int)sizeof(line), handle) != NULL)
  {
    unsigned int t_ms;
    float steer_deg;
    float yaw_deg_s;
    float speed_kmh;
    chain_input_t in;

    if ((line[0] == '#') || (strncmp(line, "t_ms", 4U) == 0))
    {
      continue;
    }

    if (sscanf(line, "%u,%f,%f,%f", &t_ms, &steer_deg, &yaw_deg_s,
               &speed_kmh) != 4)
    {
      continue;
    }

    in.t_ms = t_ms;
    in.delta_wheel_rad = steer_deg / OA_RAD_TO_DEG;
    in.yaw_rate_meas_rad_s = yaw_deg_s / OA_RAD_TO_DEG;
    in.speed_mps = speed_kmh / 3.6f;
    in.delta_valid = true;
    in.speed_valid = true;
    in.yaw_valid = true;

    app_automaton_step(&automaton, &in);

    printf("%u,%.4f,%.4f,%.4f,%.4f,%.4f,%s,%s\n",
           t_ms,
           (double)(in.delta_wheel_rad * OA_RAD_TO_DEG),
           (double)(automaton.chain.out.yaw_rate_ref_rad_s * OA_RAD_TO_DEG),
           (double)(automaton.chain.out.yaw_rate_meas_rad_s * OA_RAD_TO_DEG),
           (double)(automaton.chain.out.err_rad_s * OA_RAD_TO_DEG),
           (double)(automaton.chain.out.u_rad * OA_RAD_TO_DEG),
           app_state_name(automaton.state),
           chain_level_name(automaton.chain.out.level));

    rows++;
  }

  fclose(handle);

  fprintf(stderr, "dump_profile: строк %u, переходов %lu\n",
          rows, (unsigned long)automaton.transitions);

  return 0;
}
