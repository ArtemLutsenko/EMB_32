// Фоторезистор у подільнику напруги: 3V3 — фоторезистор — GPIO9 — 10 кОм — GND.
#pragma once

void light_sensor_init(void);

// Напруга подільника, усереднена. Більше світла — більше мілівольтів.
int light_sensor_read_mv(void);
