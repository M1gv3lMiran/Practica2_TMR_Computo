#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <esp_timer.h>
#include <esp_log.h>
#include "config.h"
#include "channel.h"
#include "heartbeat.h"
#include "supervisor.h"

static const char *TAG = "STF_P2:supervisor";

// Aqui tenemos las copias en el core1 del sensor y el checker del otro core
//--------------------------------------------------------------------------------------------------------------------
static system_task_t task_sensor_bk = {0};
static system_task_t task_checker_bk = {0};
//--------------------------------------------------------------------------------------------------------------------
