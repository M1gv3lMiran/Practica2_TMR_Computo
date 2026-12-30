#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <esp_log.h>
#include <nvs_flash.h>
#include <esp_adc/adc_oneshot.h>

#include "wifi_ap.h"
#include "irq.h"
#include "web.h"
#include "config.h"
#include "system.h"
#include "channel.h"
#include "heartbeat.h"
#include "led.h"

static const char *TAG = "STF_P2:main";

void app_main(void){

    // Aqui construimos la maquina de estados nada mas se arranca el dispositivo 
    // ya que el config solo le estamos dando el identificador a los estados 
    //--------------------------------------------------------------------------------------------------------------------
    system_t sys;
    ESP_LOGI(TAG,"Starting STF_P2 system");
    // Aqui creamos la variable que representa el sistema entero y la rellena y actua como buzon donde llegan los avisos
    // de cambio de estado
    system_create(&sys, SYS_NAME);
    // aqui lo que le decimos al buzon es que cuando llegue un aviso con el identificador de cada estado, que cambie 
    // el estado al correspondiente al del identificador 
    system_register_state(&sys,INIT);
    system_register_state(&sys,NORMAL);
    system_register_state(&sys,SENSOR_DISAGREE);
    system_register_state(&sys,CHANNEL_ALERT);
    system_register_state(&sys,CORE0_DOWN);
    system_register_state(&sys,SAFE_STOP);
    // Aqui solamente le estamos mandando un estado por defecto al buzon, indicando el estado de inicio donde se lanzan 
    // todas las tareas.
    system_set_default_state(&sys,INIT);
    //--------------------------------------------------------------------------------------------------------------------

    // Colas / Tuberias para la comunicacion entre tareas
    //--------------------------------------------------------------------------------------------------------------------
    QueueHandle_t q_sensor  = xQueueCreate(4,sizeof(sample_t)); // Tuberia: sensor -> checker
    QueueHandle_t q_c0 = xQueueCreate(8,sizeof(frame_t)); // Tueberia: checker -> MITM
    QueueHandle_t q_c1 = xQueueCreate(8,sizeof(frame_t)); // Tueberia: MITM -> supervisor
    QueueHandle_t q_sensor_bk = xQueueCreate(4,sizeof(sample_t)); // Tueberia: (relevo) sensor -> checker
    QueueHandle_t q_irq = xQueueCreate(8,sizeof(irq_evt_t));
    // Tuberia: ISR -> task_irq
    // ASSERT para verificar que todas las colas se han creado bien
    configASSERT(q_sensor && q_c0 && q_c1 && q_sensor_bk && q_irq);
    //--------------------------------------------------------------------------------------------------------------------

    // Creacion del adc compartido para las dos copias de los sensores que actuan cuando
    // se cae el core0 permitiendo que el core1 pueda leer los termistores con el relevo core0
    //--------------------------------------------------------------------------------------------------------------------
    // ! las funciones de aqui no las entiendo pero me duele la cabeza y quiero terminarlo hoy
    adc_oneshot_unit_handle_t adc;
    adc_oneshot_unit_init_cfg_t adc_cfg = {
        .unit_id = ADC_UNIT_1,
        .clk_src = ADC_RTC_CLK_SRC_DEFAULT,
    };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&adc_cfg, &adc));
    SemaphoreHandle_t adc_mutex = xSemaphoreCreateMutex();
    configASSERT(adc_mutex);
    //--------------------------------------------------------------------------------------------------------------------

    // Aqui se declaran los argumentos de cada tarea, que son los que conectan las tuberias.
    // A cada tarea le decimos de que cola lee (.in) y en que cola escribe (.out).
    // Dos tareas quedan conectadas cuando la salida de una es la entrada de la siguiente.
    //
    // Normal: sensor -> q_sensor -> checker -> q_c0 -> MITM -> q_c1 -> supervisor
    // Relevo: sensor_bk -> q_sensor_bk -> checker_bk -> q_c1 -> supervisor (sin pasar por el MITM)
    //
    // El adc y el adc_mutex son los mismos en los dos sensores porque solo hay un ADC.
    // El supervisor recibe tambien los argumentos de las copias porque es el que las lanza.
    //--------------------------------------------------------------------------------------------------------------------
    task_sensor_args_t     sensor_args     = { .out = &q_sensor,    .adc = &adc, .adc_mutex = &adc_mutex };
    task_checker_args_t    checker_args    = { .in  = &q_sensor,    .out = &q_c0 };
    task_mitm_args_t       mitm_args       = { .in  = &q_c0,        .out = &q_c1 };
    task_sensor_args_t     sensor_bk_args  = { .out = &q_sensor_bk, .adc = &adc, .adc_mutex = &adc_mutex };
    task_checker_args_t    checker_bk_args = { .in  = &q_sensor_bk, .out = &q_c1 };   
    task_supervisor_args_t supervisor_args = { .in  = &q_c1, .sensor_bk  = &sensor_bk_args, .checker_bk = &checker_bk_args };
    task_irq_args_t irq_args = { .irq_q = &q_irq };

    //--------------------------------------------------------------------------------------------------------------------

    // Aqui declaramos el manejador de estados de la maquina de estados
    //--------------------------------------------------------------------------------------------------------------------
    system_task_t task_sensor = {0}, task_checker = {0}, task_mitm = {0};
    system_task_t task_supervisor = {0}, task_hb0 = {0}, task_hb1 = {0};
    system_task_t task_irq = {0};

    STATE_MACHINE(sys){

        STATE_MACHINE_BEGIN();

        STATE(INIT){
            STATE_BEGIN();
            ESP_LOGI(TAG, "State: INIT");

            // ! no he escrito nada de esto lo he copiado y pegado tengo que revisar todo lo del STATE_INIT para abajo y explicarlo bien

            esp_err_t ret = nvs_flash_init();      // el WiFi la necesitará (paso 9)
            if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
                ESP_ERROR_CHECK(nvs_flash_erase());
                ESP_ERROR_CHECK(nvs_flash_init());
            }

            led_init();
            heartbeat_init();

            // Latidos: los dos seguidos, prioridad 1 (baja)
            system_task_start_in_core(&sys, &task_hb0, TASK_HEARTBEAT, "HB0",
                                      TASK_HEARTBEAT_STACK_SIZE, NULL, 1, CORE_MEASURE);
            system_task_start_in_core(&sys, &task_hb1, TASK_HEARTBEAT, "HB1",
                                      TASK_HEARTBEAT_STACK_SIZE, NULL, 1, CORE_SERVICE);

            // De atrás hacia delante: primero quien consume, luego quien produce
            system_task_start_in_core(&sys, &task_supervisor, TASK_SUPERVISOR, "SUPERVISOR",
                                      TASK_SUPERVISOR_STACK_SIZE, &supervisor_args, 4, CORE_SERVICE);
            system_task_start(&sys, &task_mitm, TASK_MITM, "MITM",
                              TASK_MITM_STACK_SIZE, &mitm_args, 4);          // sin núcleo fijo
            system_task_start_in_core(&sys, &task_checker, TASK_CHECKER, "CHECKER",
                                      TASK_CHECKER_STACK_SIZE, &checker_args, 4, CORE_MEASURE);
            system_task_start_in_core(&sys, &task_sensor, TASK_SENSOR, "SENSOR",
                                      TASK_SENSOR_STACK_SIZE, &sensor_args, 5, CORE_MEASURE);

            system_task_start_in_core(&sys, &task_irq, TASK_IRQ, "IRQ", TASK_IRQ_STACK_SIZE, &irq_args, 6, CORE_SERVICE);
            wifi_ap_start();
            web_start();
            
            SWITCH_ST(&sys, NORMAL);
            STATE_END();
        }

        STATE(NORMAL)
        {
            STATE_BEGIN();
            ESP_LOGI(TAG, "State: NORMAL");
            led_set(false);
            STATE_END();
        }

        STATE(SENSOR_DISAGREE)
        {
            STATE_BEGIN();
            ESP_LOGW(TAG, "State: SENSOR_DISAGREE");
            STATE_END();
        }

        STATE(CHANNEL_ALERT)
        {
            STATE_BEGIN();
            ESP_LOGW(TAG, "State: CHANNEL_ALERT");
            STATE_END();
        }

        STATE(CORE0_DOWN)
        {
            STATE_BEGIN();
            ESP_LOGE(TAG, "State: CORE0_DOWN");   
            STATE_END();
        }

        STATE(SAFE_STOP)
        {
            STATE_BEGIN();
            ESP_LOGE(TAG, "State: SAFE_STOP");
            led_set(true);                       
            STATE_END();
        }

        STATE_MACHINE_END();

        
    }
    //--------------------------------------------------------------------------------------------------------------------
}   