#include "config.h"
#include "irq.h"
#include "mitm.h"
#include "supervisor.h"

// ! faltan explicaciones

static const char *TAG = "STF_P2:task_irq";

// Tarea que acapara un nucleo para siempre
static void hang_task(void *arg)
{
    while (1) {}
}

static void hang_core(int core)
{
    ESP_LOGE(TAG, "Cuelgo el CORE%d a proposito", core);
    xTaskCreatePinnedToCore(hang_task, "HANG", 2048, NULL, 20, NULL, core);
}

SYSTEM_TASK(TASK_IRQ)
{
    TASK_BEGIN();
    ESP_LOGI(TAG, "Task IRQ running");

    task_irq_args_t *ptr_args = (task_irq_args_t *) TASK_ARGS;
    QueueHandle_t *irq_q = ptr_args->irq_q;

    irq_init(*irq_q);   // aqui, para que la ISR quede en el CORE1

    TASK_LOOP()
    {
        irq_evt_t e;
        if (xQueueReceive(*irq_q, &e, pdMS_TO_TICKS(500)) != pdTRUE) {
            continue;
        }

        int64_t now = esp_timer_get_time();
        ESP_LOGI(TAG, "IRQ %d: ISR en %lld us, tarea en %lld us",
                 e.code, (long long)(e.t_isr - e.t_raise), (long long)(now - e.t_raise));

        if (e.code >= MITM_CORRUPT && e.code <= MITM_FORGE_RAW) {
            mitm_set_mode((mitm_mode_t) e.code, 0);
        } else if (e.code == IRQ_MITM_OFF) {
            mitm_set_mode(MITM_OFF, 0);
        } else if (e.code == IRQ_HANG_CORE0) {
            hang_core(CORE_MEASURE);
        } else if (e.code == IRQ_HANG_CORE1) {
            hang_core(CORE_SERVICE);
        } else if (e.code == IRQ_RESET_STATS) {
            mitm_reset_stats();
            supervisor_reset_stats();
        } else {
            ESP_LOGW(TAG, "Codigo desconocido: %d", e.code);
        }
    }

    ESP_LOGI(TAG, "Deteniendo la tarea...");
    TASK_END();
}