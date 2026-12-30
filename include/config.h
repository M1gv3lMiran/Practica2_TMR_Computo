#ifndef __CONFIG_H__
#define __CONFIG_H__

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <hal/adc_types.h>
#include <string.h>
#include <esp_timer.h>
#include <esp_rom_crc.h>
#include <esp_log.h>
#include <esp_random.h>
#include "system.h"
#include <stdint.h>
#include <stdbool.h>
#include <esp_adc/adc_oneshot.h>

#define SYS_NAME "STF P2 System"

// ! tengo que añadir la explicacion de para que sirve cada uno de los estados
enum{
    INIT,
    NORMAL,
    SENSOR_DISAGREE,
    CHANNEL_ALERT,
    CORE0_DOWN,
    SAFE_STOP
};

//Defines para los Nucleos y tiempos
// ! añadir las explicaciones que faltan por aqui.
//--------------------------------------------------------------------------------------------------------------------
#define CORE_MEASURE 0 // core que se encarga de los sensores
#define CORE_SERVICE 1 // core que se encarga de la web, las interrupciones y el supervisor
// ! Aqui me falta saber par aque defino todas estas cosas - lo pone en la guia (leer)
#define SAMPLE_PERIOD_MS 200 // cada cuanto se me mide y se envia una trama
#define HB_PERIOD_MS 100 // cada cuanto se envia un heartbeat
#define HB_TIMEOUT_MS 500 // tiempo que se puede estar sin un latido antes de considerar que un núcleo este muerto
#define FRAME_MAX_AGE_MS 400 // tiempo maximo que puede tardar una trama en llegar antes de considerarla obsoleta
#define ALERT_THRESHOLD 3 // cantidad de tramas falladas seguidas antes de pasar a channel_alert
#define DATA_TIMEOUT_MS 2000 // ! no entiendo muy bien para uqe sirve esto.
//--------------------------------------------------------------------------------------------------------------------

//Defines para los termistores y la comparación -- igual que en las practicas de clase
//--------------------------------------------------------------------------------------------------------------------
#define N_SENSORS 2 // número de sensores termistores
#define THERM1_ADC_CHANNEL ADC_CHANNEL_6 // canal del primer termistor
#define THERM1_PWR_GPIO 25 // pin de alimentación del primer termistor
#define THERM2_ADC_CHANNEL ADC_CHANNEL_7 // canal del segundo termistor
#define THERM2_PWR_GPIO 26 // pin de alimentación del segundo termistor


#define DMR_MAX_DIFF_C 1.5f // diferencia máxima de temperatura 
#define T_MIN_C -10.0f // temperatura mínima
#define T_MAX_C 90.0f // temperatura máxima
#define MAX_STEP_C 3.0f // salto maximo creible entre dos muestras.

#define SERIES_RESISTANCE   10000     // resistencia fija del divisor (10 kΩ)
#define NOMINAL_RESISTANCE  10000     // resistencia de la NTC a 25 ºC
#define NOMINAL_TEMPERATURE 298.15f   // 25 ºC en kelvin
#define BETA_COEFFICIENT    3950      // constante B de la NTC
//--------------------------------------------------------------------------------------------------------------------

//Opciones del experimento
//--------------------------------------------------------------------------------------------------------------------
#define CFG_USE_CRC 1 // comprobar el CRC de cada trama
#define CFG_USE_SEQ 1 // comprueba el numero de secuencia y la edad de la trama
#define CFG_USE_HMAC 1 // ayuda a firmar cada trama con un codigo  con HMAC-SHA256 
//! No se para qe sirve esto pero lo quiero aprender porque tiene que ver con cryptografia y seguridad, que es un tema que me interesa mucho.
//--------------------------------------------------------------------------------------------------------------------

// ! no se que poner de explicacion de esto 
//--------------------------------------------------------------------------------------------------------------------
#define SENS_OK 0 
#define SENS_S0_BAD (1 << 0) //bit 0: el sensor 0 no pasa rango o salto
#define SENS_S1_BAD (1 << 1) //bit 1: el sensor 1 no pasa rango o salto 
#define SENS_DISAGREE (1 << 2) // los dos son creibles es decir que coinciden
//--------------------------------------------------------------------------------------------------------------------

// Aqui vamos a definir los argumentos de las tareas
// cada system_task sirve para declarar la tarea para que el sistema sepa que existe y pueda crearla.
// Los typedef sirve para poder pasarle los arguemntos necesarios a la tarea que se va a crear.
//--------------------------------------------------------------------------------------------------------------------
SYSTEM_TASK(TASK_SENSOR);
typedef struct{
    //Cola que usa cada sensor para dejar la muestra/trama con las temperaturas que lee el checker
    QueueHandle_t *out;
    // Conversor que se encarga de leer los termistores. Solo se puede declarar 1 en esp32 por que de esta forma ya 
    // le reservamos memoria en el main y evitamos que las copias del supervisor intnente reservar d enuevo memoria 
    // para el adc lo que provocaria que el esp32 se reiniciara ya se le pasa este valor 
    adc_oneshot_unit_handle_t *adc;  
    // vale necesitamos el adc_mute porque en el caso de que se cuelga el core0 porque estamos haciendo tolerancias 
    // a fallos y empiece a correr la copia que se encarga de medir valores en el momento que vuelve el core a funcionar 
    // puede haber un problema con el adc porque tanto el core como la copia estarian intentando entrar en el adc lo que
    // puede ocasionar problemas por eso el uso del mutex
    SemaphoreHandle_t *adc_mutex; 
}task_sensor_args_t;
// Tamaño de la pila del sensor, se usara despues en el main
#define TASK_SENSOR_STACK_SIZE 4096
// Tiempo maximo del sensor, se usara despues en el main 
#define TASK_SENSOR_TIMEOUT_MS 2000

SYSTEM_TASK(TASK_CHECKER);  
typedef struct{
    // cola de entrada que contiene las tramas que recive el checker de los sensores
    QueueHandle_t *in; 
    // cola de salida de las que contiene, tras comprobar tanto el rango como el salto maximo 
    // un resultado empaquetado e una trama (secuencia, hora, CRC y MAC)
    // esta es la salida del CORE0 hacia el canal de comunicacion con el CORE1
    QueueHandle_t *out; 
}task_checker_args_t;
#define TASK_CHECKER_STACK_SIZE 4096
#define TASK_CHECKER_TIMEOUT_MS 2000

SYSTEM_TASK(TASK_MITM);
typedef struct{
    // cola de entrada que contiene las tramas que salen del CORE0
    QueueHandle_t *in;
    // Aqui es donde se reeenvia la trama hacia el CORE1, tras pasar por el MITM
    // ! el claude habla aqui algo del atacante pero no lo he entendido del todo bien 
    QueueHandle_t *out; 
}task_mitm_args_t;
#define TASK_MITM_STACK_SIZE    4096
#define TASK_MITM_TIMEOUT_MS    2000


SYSTEM_TASK(TASK_MONITOR);
#define TASK_MONITOR_STACK_SIZE 3072
#define TASK_MONITOR_TIMEOUT_MS 1000

SYSTEM_TASK(TASK_SUPERVISOR);
typedef struct{
    // Las tramas que llegan al CORE1. Las cuales validamos y se decide el estado del sistema 
    // no tiene una cola de salida porque el estado se guarda en una variable global (status_t) que
    // es leida por la web.
    QueueHandle_t *in;
    // Argumentos del sensor que actua como relevo cuando se cae el core0
    task_sensor_args_t *sensor_bk;
    // Argumentos del checker de relevo
    task_checker_args_t *checker_bk;
}task_supervisor_args_t;
#define TASK_SUPERVISOR_STACK_SIZE 4096
#define TASK_SUPERVISOR_TIMEOUT_MS 2000
#define LED_GPIO                   GPIO_NUM_2   // LED azul de la placa
#define CORE1_DOWN_RESTART_MS      3000         // CORE1 caído este tiempo = reinicio

SYSTEM_TASK(TASK_IRQ);
typedef struct{
    // cola donde la ISR deja el código del botón pulsado en la web. La ISR deja el código y la tarea 
    // hace el trabajo de verdad: activar un modo del MITM, colgar un núcleo o poner los contadores a cero.
    QueueHandle_t *irq_q;
}task_irq_args_t;
#define TASK_IRQ_STACK_SIZE 4096
#define TASK_IRQ_TIMEOUT_MS 1000

SYSTEM_TASK(TASK_HEARTBEAT);             // sin struct de argumentos: no usa ninguno
#define TASK_HEARTBEAT_STACK_SIZE 3072
#define TASK_HEARTBEAT_TIMEOUT_MS 1000
//---------------------------------------------------------------------------------------------------------------------

//Declaracion del samle_t para el task_sensor
//---------------------------------------------------------------------------------------------------------------------
typedef struct{
    // array de muestras de los sensores
    uint16_t lsb[N_SENSORS];
    // array de temperaturas de los sensores 
    float t[N_SENSORS];
    // esp_timer_get_time() al medir 
    int64_t t_us; 
}sample_t;
//---------------------------------------------------------------------------------------------------------------------

#endif