
#include "heartbeat.h"
#include <esp_attr.h>
#include <esp_system.h>
#include "led.h"
#include <esp_log.h>

static const char *TAG = "STF_P2:heartbeat";

// ! los comentarios de este archivo son los de claude directamente porque es simpre igual en los .c de funciones

// Datos compartidos entre los dos cores
// en la Posicion [0] = CORE0
// en la Posicion [1] = CORE1
// Aqui cada nucleo puede escribir sobre su poscion y solo puede leer la del otro
//--------------------------------------------------------------------------------------------------------------------
static volatile uint32_t hb_count[2] = {0,0}; // count de cada uno de los nucleos
static volatile int64_t hb_last_us[2] = {0,0}; // ultimo latido de cada uno de los nucleos
static portMUX_TYPE hb_mux = portMUX_INITIALIZER_UNLOCKED; // se utiliza para inicializar el mutex para la seccion crítica
#define RESET_MAGIC 0xC0DE1DEAu // ! no se para lo que sirve todavia
RTC_NOINIT_ATTR static uint32_t rst_magic; // ! no se para que sirve
RTC_NOINIT_ATTR static uint32_t core1_resets; // ! no se para que sirve
//--------------------------------------------------------------------------------------------------------------------

//--------------------------------------------------------------------------------------------------------------------
void heartbeat_beat(int core){
    int64_t now = esp_timer_get_time();      // se lee fuera del cerrojo: cuanto menos dentro, mejor
    portENTER_CRITICAL(&hb_mux);
    hb_count[core]++;
    hb_last_us[core] = now;
    portEXIT_CRITICAL(&hb_mux);
}
//--------------------------------------------------------------------------------------------------------------------

//--------------------------------------------------------------------------------------------------------------------
int64_t heartbeat_age_us(int core)
{
    portENTER_CRITICAL(&hb_mux);
    int64_t last = hb_last_us[core];         // copia con el cerrojo puesto
    portEXIT_CRITICAL(&hb_mux);
    return esp_timer_get_time() - last;      // ahora - último latido
}
//--------------------------------------------------------------------------------------------------------------------

//--------------------------------------------------------------------------------------------------------------------
bool heartbeat_alive(int core)
{
    return heartbeat_age_us(core) < (int64_t)HB_TIMEOUT_MS * 1000;
}
//--------------------------------------------------------------------------------------------------------------------

//--------------------------------------------------------------------------------------------------------------------
uint32_t heartbeat_count(int core)
{
    return hb_count[core];                   // 32 bits: se lee de una vez, sin cerrojo
}
//--------------------------------------------------------------------------------------------------------------------

//--------------------------------------------------------------------------------------------------------------------
SYSTEM_TASK(TASK_HEARTBEAT)
{
    TASK_BEGIN();
	ESP_LOGI(TAG,"Task Hearbeat running");

    int me = xPortGetCoreID(); // meto en la variable me el core en el que estoy
    int other = 1 - me; // meto en la varible other el otro core que solo puedo leer
    bool other_was_alive = false; //al arrancar no hemos visto latir el otro core por lo que no sabemos si esta vivo.

   
    TickType_t last_wake = xTaskGetTickCount();

    TASK_LOOP()
    {   
        // primero de todo hacemos latir el core para saber que esta aquí
        heartbeat_beat(me);

        // Vigilamos el otro que solo avisa cuando cambia y no por temporizacion que podria dar problemas
        bool other_alive = heartbeat_alive(other);

        if(other_alive != other_was_alive){
            if(!other_alive){
                ESP_LOGE(TAG, "CORE%d: el CORE%d ha dejado de latir", me, other);
            }else{
                ESP_LOGI(TAG, "CORE%d: el CORE%d late", me, other);
            }

            other_was_alive = other_alive;
        }

        // ! no entiendo que hago aqui mejorar 
        if(me == CORE_MEASURE){
            bool other_seen = heartbeat_count(other) > 0;
            if(other_seen && !other_alive){
                led_toggle();
                if(heartbeat_age_us(other) > (int64_t)CORE1_DOWN_RESTART_MS * 1000){
                    core1_resets++;
                    ESP_LOGE(TAG,"CORE1 caido mas de %d ms: reinicio", CORE1_DOWN_RESTART_MS);
                    esp_restart();
                }
            }
        }

        // Dormimos hasta el siguiente latido, a ritmo fijo
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(HB_PERIOD_MS));

    }

    ESP_LOGI(TAG, "Deteniendo tarea Hearbeat");
    TASK_END();
}
//--------------------------------------------------------------------------------------------------------------------

//! supongo que sera algo para poner valore spor defecto
//--------------------------------------------------------------------------------------------------------------------
void heartbeat_init(void){ 
    // Aqui lo que hacemos es para que nada mas iniciar el heartbeat tenga unos valores por defecto que conocemos
    // y no tengamos valores basura
    // ! porque son estas variables en especifico no lo se
    if (rst_magic != RESET_MAGIC){
        rst_magic = RESET_MAGIC;
        core1_resets = 0;
    }
    ESP_LOGI(TAG, "Reinicios por caida del CORE1: %lu", (unsigned long)core1_resets);
}
//--------------------------------------------------------------------------------------------------------------------

//! creo que cuenta la cantidad de reseteos que ha tenido el core1
//--------------------------------------------------------------------------------------------------------------------
uint32_t heartbeat_core1_resets(void){
    // aqui lo que retornamos es el numero de reseteos que han ocurrido en el core 1
    return core1_resets; 
}
//--------------------------------------------------------------------------------------------------------------------

