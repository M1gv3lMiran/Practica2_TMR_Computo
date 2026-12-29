#ifndef __THERM_H__
#define __THERM_H__
#include <stdbool.h>
#include <esp_adc/adc_oneshot.h>
#include <hal/adc_types.h>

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
#include <driver/gpio.h>
#include <esp_rom_sys.h>

#define ST_TIME 1000 //tiempo de estabilización del divisor de tensión en ms

typedef struct therm_conf_t
{
    gpio_num_t p_gpio; // tipo de dato que se declara en ESP32 que alimenta el divisor de tensión del termistor
    adc_oneshot_unit_handle_t adc_hdlr;
    adc_channel_t adc_channel;
    bool is_configured;
}therm_t; //una estructura que permitee guardar la config del termistor y el manejador del ADC para poder leerlo en cualquier momento.

// funcionesº
esp_err_t therm_config(therm_t* thermistor ,adc_oneshot_unit_handle_t adc,adc_channel_t channel,gpio_num_t p_gpio);

float therm_read_t(therm_t *thermistor);
float therm_read_v (therm_t *thermistor);
uint16_t therm_read_lsb(therm_t *thermistor);

// funciones útiles de conversión
float _therm_v2t(float v);
float _therm_lsb2v(uint16_t lsb);


//funciones para el divisor de tensión
esp_err_t therm_on(therm_t *thermistor);
esp_err_t therm_off(therm_t *termistor);

#endif
//...