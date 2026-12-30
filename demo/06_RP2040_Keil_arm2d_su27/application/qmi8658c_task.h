#ifndef QMI8658C_TASK_H
#define QMI8658C_TASK_H
#include <stdint.h>

uint8_t qmi8658c_init(void);
void qmi8658c_task(uint32_t now_ms);
#endif
