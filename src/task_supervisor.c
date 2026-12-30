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

// Funcion a la que llama el core1 cuando ve que se ha caido el core 0 para lanzar el relevo
//--------------------------------------------------------------------------------------------------------------------
static void backup_start(system_t *sys, task_sensor_args_t *s_args, task_checker_args_t *c_args){
    // ! no entiendo para que sirve el if aqui la tarea si pero para que la mete dentro del if no 
    if(system_task_alive(sys,&task_sensor_bk)){
        return;
    }

    ESP_LOGW(TAG,"CORE0 caido: lanzo el relevo de medida en el CORE1");

    system_task_start_in_core(sys,&task_sensor_bk,TASK_SENSOR, "SENSOR_BK" , TASK_SENSOR_STACK_SIZE, s_args, 5, CORE_SERVICE);
    system_task_start_in_core(sys,&task_checker_bk,TASK_CHECKER, "CHECKER_BK" , TASK_CHECKER_STACK_SIZE, c_args, 4, CORE_SERVICE);
}
//--------------------------------------------------------------------------------------------------------------------

// Funcion a la que llama el core 1 cuando a visto que el core 0 a vuelto a estar activo y quiere para el relevo
//--------------------------------------------------------------------------------------------------------------------
static void backup_stop(system_t *sys){
    // ! sigo sin entender lo del return
    if(!system_task_alive(sys,&task_sensor_bk)){
        return;
    }

    ESP_LOGW(TAG, "CORE0 de vuelta: paro el relevo del CORE1");

    system_task_stop(sys, &task_sensor_bk, TASK_SENSOR_TIMEOUT_MS);
    system_task_stop(sys, &task_checker_bk, TASK_CHECKER_TIMEOUT_MS);
}
//--------------------------------------------------------------------------------------------------------------------

// variables para el estado del supervisor y para inicializar el semaforo del mutex
//--------------------------------------------------------------------------------------------------------------------
static status_t status = {.state = INIT};
static portMUX_TYPE status_mux = portMUX_INITIALIZER_UNLOCKED;
//--------------------------------------------------------------------------------------------------------------------

// funcion para conseguir el valor del estatus
//--------------------------------------------------------------------------------------------------------------------
void supervisor_get_status(status_t *out){
    portENTER_CRITICAL(&status_mux);
    *out = status;
    portEXIT_CRITICAL(&status_mux);

}
//--------------------------------------------------------------------------------------------------------------------

// ! Contador que incrementa el tipo de errores o aciertos del supervisor??
//--------------------------------------------------------------------------------------------------------------------
static void count_result(ch_result_t r){
    portENTER_CRITICAL(&status_mux);
    switch (r){
        case CH_OK:
            status.n_ok++;
            break;
        case CH_BAD_CRC:
            status.n_bad_crc++;
            break;
        case CH_BAD_MAC:
            status.n_bad_mac++;
            break;
        case CH_REPLAY:
            status.n_replay++;
            break;
        case CH_GAP:
            status.n_gap++;
            break;
        case CH_STALE:
            status.n_stale++;
            break;
    }
    portEXIT_CRITICAL(&status_mux);
}
//--------------------------------------------------------------------------------------------------------------------

// ! falta explicacion
//--------------------------------------------------------------------------------------------------------------------
void supervisor_reset_stats(void){
    portENTER_CRITICAL(&status_mux);
    status.n_ok = status.n_gap = 0;
    status.n_bad_crc = status.n_bad_mac = status.n_replay = status.n_stale = 0;
    portEXIT_CRITICAL(&status_mux);
}
//--------------------------------------------------------------------------------------------------------------------

//--------------------------------------------------------------------------------------------------------------------
SYSTEM_TASK(TASK_SUPERVISOR)
{	
	TASK_BEGIN();
	ESP_LOGI(TAG,"Task Supervisor running");

	// Recibe los argumentos de configuración de la tarea y los desempaqueta
	task_supervisor_args_t* ptr_args = (task_supervisor_args_t*) TASK_ARGS;
    QueueHandle_t *in = ptr_args->in;
    // ! esto no entiendo porque la __ para que sirve
	system_t *sys = __task->system;

    uint32_t last_seq = 0; //! esto es para algo del channel
    uint8_t history = 0; // aqui si alguno de los bits es 1 eso quiere decir que de las ultimas 8 tramas hay fallos
    uint8_t current = INIT; // estado actual que ya hemos enunciado

    // tenemos que entrar en la seccion critica para no emopezar desde el tiempo del SAFE_STOP
    portENTER_CRITICAL(&status_mux);
    status.last_valid_us = esp_timer_get_time(); 
    portEXIT_CRITICAL(&status_mux);

	TASK_LOOP()
	{
		frame_t f;
        
        // en el if lo que hacemos es recibir la trama en in y copiarla en f esperando como mucho un latido 
        if(xQueueReceive(*in,&f,pdMS_TO_TICKS(HB_PERIOD_MS)) == pdTRUE){
            // aqui hace las comprobaciones del canal y el numero de errores o aciertos se guarda en r, tambien se actualizan los valores de los &
            ch_result_t r = channel_check(&f,&last_seq);
            // se suma 1 al contador de acierto o fallo de r segun lo que se haya recibido referente a la trama
            count_result(r);

            bool bad = false;

            if(r != CH_OK){
                bad = true;
            }

            // ! esto hay que cambiarlo para qeu sea mas facil de entender 
            history = (history << 1) | (bad ? 1 : 0); 

            if(r == CH_OK || r == CH_GAP){

                //guardamos dentro de la variable status todos los datos importantes de la trama que se ha enviado
                portENTER_CRITICAL(&status_mux);
                status.sensor_status = f.p.sensor_status;
                status.src_core = f.p.src_core;
                for(int k=0;k<N_SENSORS;k++){
                    status.raw[k] = f.p.raw[k];
                }
                if(f.p.valid){
                    status.temp = f.p.temp;
                    status.last_valid_us = esp_timer_get_time();

                }
                portEXIT_CRITICAL(&status_mux);

            }else{
                ESP_LOGW(TAG, "Trama rechazada (%d), seq %lu", (int)r, (unsigned long)f.p.seq);
            }
        }

        // para reunir las pistas de lo que se ha enviado creamos un estatus s donde vemos que estado tiene y registramos tiempo actual
        status_t s;
        supervisor_get_status(&s);
        int64_t now = esp_timer_get_time();

        //preguntas que hacemos 
        // primero se guardan cuantos latidos ha dado el core desde que se incio
        bool core0_seen  = heartbeat_count(CORE_MEASURE) > 0;
        // Aqui miramos si el core sigue vivo o no depoendiendo de si el latido ha sido hace mas de 800ms
        bool core0_alive = heartbeat_alive(CORE_MEASURE);
        // cantidad de tramas que estan mal dependiendo del numero de 1 que hay en el history 
        int  n_bad       = __builtin_popcount(history);    
        // aqui lo que guardamos es si llevamos mucho tiempo sin una temperatura buena porque eso puede ser un fallo
        bool no_data     = (now - s.last_valid_us) > (int64_t)DATA_TIMEOUT_MS * 1000;

        // creamos una variable auxiliar apra ver cual de las condiciones ocurre antes y saber en que estado estamos
        uint8_t next;
        if(core0_seen && !core0_alive){
            next = CORE0_DOWN;
        }else if(n_bad >= ALERT_THRESHOLD){
            next = CHANNEL_ALERT;
        }else if(no_data){
            next = SAFE_STOP;
        }else if(s.sensor_status != SENS_OK){
            next = SENSOR_DISAGREE;
        }else{
            next = NORMAL;
        }

        // Ahora vemos si hay relevo, para en ese caso activar el backup del supervisor o si ha vuelto el core0 parar el backup
        // ! modificacion porque sino esta comprobacion va a estar quitando potencia porque va a estar todo el rato hacendo el backup stop mientras que no se cae el relevo
        if(next == CORE0_DOWN){
            backup_start(sys, ptr_args->sensor_bk, ptr_args->checker_bk);
        }else{                    
            backup_stop(sys);
        }

        // En caso de que haya un cambio tenemos que anunciarlo
        if(next != current){
            ESP_LOGW(TAG, "Estado %d -> %d (malas %d/8)", current, next, n_bad);
            current = next;
            portENTER_CRITICAL(&status_mux);
            status.state = next;
            portEXIT_CRITICAL(&status_mux);
            // ! esto no se seguro lo que es ahora mismo tengo que repasarlo
            SWITCH_ST_FROM_TASK(next);
        }

	}
	ESP_LOGI(TAG,"Deteniendo la tarea...");
	TASK_END();
}
//--------------------------------------------------------------------------------------------------------------------
