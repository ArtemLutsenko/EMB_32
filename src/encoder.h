// Поворотний енкодер (KY-040) на апаратному лічильнику PCNT.
#pragma once

void encoder_init(void);

// Скільки клацань зроблено після попереднього виклику: >0 — вправо, <0 — вліво.
int encoder_read_steps(void);
