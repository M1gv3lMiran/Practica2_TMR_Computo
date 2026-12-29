// ! Limpiar un chin este codigo porque esta super sucio.
#include <time.h>
#include <stdio.h>
#include <math.h>
#include <sys/time.h>
#include <string.h>

// freertos
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

// espidf
#include <esp_system.h>
#include <esp_event.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <esp_adc/adc_oneshot.h>

// propias
#include "config.h"
#include "therm.h"

static const char *TAG = "STF_P2:task_sensor";
// ! cambios porque hemos quitado una variable global

// esta tarea temporiza la lectura de un termistor. 
// Para implementar el periodo de muestreo, se utiliza un semáforo declarado de forma global 
// para poder ser utilizado desde esta rutina de expiración del timer.
// Cada vez que el temporizador expira, libera el semáforo
// para que la tarea realice una iteración. 

// ! supose to be esto hay que quitarlo pero no me ha quedado muy claro porque
// static SemaphoreHandle_t semSample = NULL;

static void tmrSampleCallback(void* arg)
{
	//! supuestamente aqui lo que me dice que esto hace referencia a que el arg es el semáforo de esta copia - no lo entiendo
	xSemaphoreGive((SemaphoreHandle_t)arg);
}

// Tarea SENSOR
SYSTEM_TASK(TASK_SENSOR)
{	
	TASK_BEGIN();
	ESP_LOGI(TAG,"Task Sensor running");

	// Recibe los argumentos de configuración de la tarea y los desempaqueta
	task_sensor_args_t* ptr_args = (task_sensor_args_t*) TASK_ARGS;
    QueueHandle_t *out = ptr_args->out; // ! cambio
	uint64_t period_us = SAMPLE_PERIOD_MS * 1000; //! cambio que hemos hecho explicar despues
    TickType_t wdt_ticks = pdMS_TO_TICKS(SAMPLE_PERIOD_MS * 12 / 10); // ! cambio que hemos hecho explicar despues

	// ! cambios paso 8 que no estoy entendiendo del todo bien
    adc_oneshot_unit_handle_t adc_hdlr = *ptr_args->adc; 
	SemaphoreHandle_t adc_mutex = *ptr_args->adc_mutex;
	SemaphoreHandle_t semSample = xSemaphoreCreateBinary();
    
    // ! cambio ya que hemos quitado el t1 y t1¡2
	therm_t therm[N_SENSORS] = {0};

	ESP_ERROR_CHECK(therm_config(&therm[0], adc_hdlr, THERM1_ADC_CHANNEL, THERM1_PWR_GPIO)); // ! cambio
	ESP_ERROR_CHECK(therm_config(&therm[1], adc_hdlr, THERM2_ADC_CHANNEL, THERM2_PWR_GPIO)); // ! cambio

	// Crea y establece una estructura de configuración para el temporizador
	const esp_timer_create_args_t tmrSampleArgs = {
		.callback = &tmrSampleCallback,
		.arg = semSample,
		.name = "Timer Configuration"
	};

	// Lanza el temporizador, conel periodo de muestreo recibido como parámetro
	esp_timer_handle_t tmrSample;
	ESP_ERROR_CHECK(esp_timer_create(&tmrSampleArgs, &tmrSample));
	ESP_ERROR_CHECK(esp_timer_start_periodic(tmrSample, period_us));

	
    // ! cambios de nombre que hemos hecho 
	const adc_channel_t therm_channels[N_SENSORS] = {
		THERM1_ADC_CHANNEL,
		THERM2_ADC_CHANNEL,
	};

	const gpio_num_t therm_gpios[N_SENSORS] = {
		THERM1_PWR_GPIO,
		THERM2_PWR_GPIO
	};

	for(int k = 0; k < N_SENSORS; k++)
	{
		ESP_ERROR_CHECK(therm_config(&therm[k], adc_hdlr, therm_channels[k], therm_gpios[k]));
	}

	// Loop
	TASK_LOOP()
	{
		// Se bloquea a la espera del semáforo. Si el periodo establecido se retrasa un 20%
		// el sistema se reinicia por seguridad. Este mecanismo de watchdog software es útil
		// en tareas periódicas cuyo periodo es conocido. 


		if(xSemaphoreTake(semSample, wdt_ticks))// cambio hecho para que el tiempo se calcule antes de la tarea y no en cada iteración
		{	

			sample_t s = {0}; // ! quitamos la variable msg. añadir la explicacion
			
			// ! no entiendo esta parte, explicar despues en conjunto con todo 
			// creo que lo que esta esperando es la key para entrar dentro del adc la mitad del periodo
			// àra poder entrar y hacer lo del for en el caso de que otro proceso este usando el adc en este
			// moment pues sale el mensaje y se vuelve al principio del buffer
			if (xSemaphoreTake(adc_mutex, pdMS_TO_TICKS(SAMPLE_PERIOD_MS / 2)) != pdTRUE) {
				ESP_LOGW(TAG, "ADC ocupado. Muestra saltada");
				continue;
			}

			for(int k = 0; k < N_SENSORS; k++)
			{
				therm_on(&therm[k]);
				s.lsb[k] = therm_read_lsb(&therm[k]);
                s.t[k] = _therm_v2t(_therm_lsb2v(s.lsb[k]));
				therm_off(&therm[k]);
			}
            
			// ya he terminado con el adc devuelve la llave porque ya no la necesita
			xSemaphoreGive(adc_mutex); 

            // ! añadimos esto pero no se porque.
            s.t_us = esp_timer_get_time();

			if(xQueueSend(*out, &s, 0) != pdTRUE)
			{
				ESP_LOGI(TAG, "Buffer voter lleno. Lectura perdida");
			}
			
		}
		else
		{
			ESP_LOGI(TAG,"Watchdog (soft) failed");
			esp_restart();
		}
	}
	
	ESP_LOGI(TAG,"Deteniendo la tarea...");
	// detención controlada de las estructuras que ha levantado la tarea
	ESP_ERROR_CHECK(esp_timer_stop(tmrSample));
	ESP_ERROR_CHECK(esp_timer_delete(tmrSample));
	vSemaphoreDelete(semSample);
	TASK_END();
}