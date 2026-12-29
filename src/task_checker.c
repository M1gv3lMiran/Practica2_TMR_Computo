#include <math.h>
#include "config.h"
#include "channel.h"

static const char *TAG = "STF_P2:task_checker";

//! no se la funcionalidad de esta funcion 
//! no se la funcion isnan no se porque 
//! de donde sacas lo del have_prev
static bool plausible(float t,float prev, bool have_prev){
    if(isnan(t) || t < T_MIN_C || t > T_MAX_C){
        return false;
    }

    if(have_prev && fabsf(t - prev) > MAX_STEP_C){
        return false;
    }

    return true;
}

//! voy a pillar el de la practica y voy a hacer los cambios sobre él
SYSTEM_TASK(TASK_CHECKER)
{
    TASK_BEGIN();
	ESP_LOGI(TAG,"Task Checker running");

    task_checker_args_t *ptr_args = (task_checker_args_t*) TASK_ARGS; // sirve para crear un objeto con los arguemntos del checker
    QueueHandle_t *in = ptr_args->in; // muestras del sensor
    QueueHandle_t *out = ptr_args->out; //tramas que van hacia el canal

    float prev[N_SENSORS] = {0}; //ultima lectura de cada sensor
    bool have_prev[N_SENSORS] = {false}; //se declara como false porque no hay nada que comparar
    TickType_t wait = pdMS_TO_TICKS(SAMPLE_PERIOD_MS*2); //! no entiendo para que se usa esto se que tiene que ver con el XQueueRecive

    TASK_LOOP()
    {   
        sample_t s; // ! falta explicacion
        
        // Control de errores apra saber si estamos consiguiendo muestras de los sensores o no esta llegando nada
        //-------------------------------------------------------------------------------------------------------
        if (xQueueReceive(*in,&s,wait) != pdTRUE)
        {
            ESP_LOGW(TAG,"No llegan muestras de los sensores.");
            continue;
        }
        //-------------------------------------------------------------------------------------------------------

        //Pruebas propias de cada sensor
        // ! pero no estoy seguro si son controles de errores para cada sensor
        // ! supuestamente lo que hacemos es tomar la referencia pero no se que es lo que se hace
        // ! creo que es para sacar la referencia al principio para que despues si hay algun cambio en el sensor pornerlo en degradado
        //-------------------------------------------------------------------------------------------------------
        bool ok[N_SENSORS];
        for(int k = 0;k < N_SENSORS;k++){
            ok[k] = plausible(s.t[k],prev[k],have_prev[k]);
            if(s.t[k] >= T_MIN_C && s.t[k] <= T_MAX_C){
                prev[k] = s.t[k];
                have_prev[k] = true;
            }
        }
        //-------------------------------------------------------------------------------------------------------

        // Proceso para montar la trama.
        // ! meter la explicacion bien de que hacemos aqui porque no me estoy enterando
        //-------------------------------------------------------------------------------------------------------
        frame_t f;
        memset(&f,0,sizeof(f)); // ! Aqui antes creo que usabamos un memcpy y no poniamos 0 sino ptr porqeu aqui lo hacemos asi
        f.p.src_core = xPortGetCoreID();  //sacamos el nucleo, como estamos en el task checker normalmente va a ser el nucleo 0 pero puede ser el 1 si estamos en la copia de relevo
        for(int k = 0;k<N_SENSORS;k++){
            f.p.raw[k] = s.t[k];
        }

        // ! este if no se porque es de !ok[] que significa que no existe ????
        // ! tampoco se lo que significa el |= 
        if(!ok[0]){
            f.p.sensor_status |= SENS_S0_BAD;
        }

        if(!ok[1]){
            f.p.sensor_status |= SENS_S1_BAD;
        }
        //-------------------------------------------------------------------------------------------------------
        
        // DMR para decidir el valor que se envia al monitor.
        //-------------------------------------------------------------------------------------------------------
        if (ok[0] && ok[1]){ // cuando se estan dando valores creibles en ambos sensores, es decir que estan dentro del rango
            if(fabsf(s.t[0] - s.t[1]) <= DMR_MAX_DIFF_C){ // ! aqui no entiendo el fabsf porque lo demas si lo entiendo lo que estamos viendo es si estamos dentro del rango
                f.p.temp = (s.t[0] + s.t[1]) / 2.0f;
                f.p.valid = true;
            }else{
                f.p.sensor_status |= SENS_DISAGREE;
                f.p.valid = false;
            }
        }else if(ok[0]){ //esto es solo cuando se estan dando valores creibles en el sensor 0 
            f.p.temp = s.t[0];
            f.p.valid = true;
        }else if(ok[1]){ // esto es cuando se dan valores creibles dentro del sensor 1
            f.p.temp = s.t[1];
            f.p.valid = true;
        }else { // esot es cuando no se dan valores creibles en ninguno de los sensores
            f.p.valid = false;
        }     
        //-------------------------------------------------------------------------------------------------------

        channel_seal(&f); 

        // ! no se para que sirve esto y me tengo que mirar bien para que sirven las colas de envio y de recibo
        // ! vaya se que sirve para saber que la cola esta llena en ese momento que se estan perdidendo tramas pero ya esta
        //-------------------------------------------------------------------------------------------------------
        if(xQueueSend(*out,&f,0) != pdTRUE){    
            ESP_LOGW(TAG, "Cola que se llena. Trama perdida.");
        }
        //-------------------------------------------------------------------------------------------------------
    }

    ESP_LOGI(TAG, "Deteniendo tarea Checker");
    TASK_END();
}