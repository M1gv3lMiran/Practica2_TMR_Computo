#include "therm.h"
#include "config.h"


esp_err_t therm_config(therm_t* thermistor ,adc_oneshot_unit_handle_t adc,adc_channel_t channel, gpio_num_t p_gpio) {

    if (thermistor == NULL || adc == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    thermistor->is_configured = false;

    const adc_oneshot_chan_cfg_t channel_cfg = {
        .atten = ADC_ATTEN_DB_11,
        .bitwidth = ADC_BITWIDTH_12,
    };

    esp_err_t err = adc_oneshot_config_channel(adc, channel, &channel_cfg);
    if (err != ESP_OK) {
        return err;
    }

    const gpio_config_t gpio_cfg = {
        .pin_bit_mask = 1ULL << p_gpio,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };

    err = gpio_config(&gpio_cfg);  

    if(err != ESP_OK) {
        return err;
    }

    thermistor->adc_hdlr = adc;
    thermistor->adc_channel = channel;
    thermistor->is_configured = true;
    thermistor->p_gpio = p_gpio;
    return ESP_OK;
}

uint16_t therm_read_lsb(therm_t *thermistor){
    if (thermistor == NULL) {
        ESP_ERROR_CHECK(ESP_ERR_INVALID_ARG);
    }
    if (!thermistor->is_configured || thermistor->adc_hdlr == NULL) {
        ESP_ERROR_CHECK(ESP_ERR_INVALID_STATE);
    }

    int raw_value = 0;
    ESP_ERROR_CHECK(adc_oneshot_read(thermistor->adc_hdlr, thermistor->adc_channel, &raw_value));
    return raw_value;
}

float therm_read_v(therm_t *thermistor){
    return _therm_lsb2v(therm_read_lsb(thermistor));
}

float therm_read_t(therm_t *thermistor){
    return _therm_v2t(therm_read_v(thermistor));
}

float _therm_lsb2v(uint16_t lsb) {
    return (float) ((lsb) * 3.3f / 4095.0f);
}

float _therm_v2t(float v){
    
    float r_ntc = SERIES_RESISTANCE * (3.3 - v) / v;

    // Ecuación de Steinhart-Hart, que relaciona la resistencia que ofrece un material semiconductor 
    // con la variación de la temperatura en Kelvin, de acuerdo a unos coeficientes que caracterizan
    // al semiconductor en cuestión (están definidos en config.h) 
    float t_kelvin = 1.0f / (1.0f / NOMINAL_TEMPERATURE + (1.0f / BETA_COEFFICIENT) * log(r_ntc / NOMINAL_RESISTANCE));

    // Resultado en grados centígrados
    return(t_kelvin - 273.15f);
}


esp_err_t therm_on(therm_t *termistor){
    if(termistor == NULL || !termistor->is_configured) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = gpio_set_level(termistor->p_gpio, 1);

    esp_rom_delay_us(ST_TIME); // Espera el tiempo de estabilización del divisor de tensión
    return err;
}

esp_err_t therm_off(therm_t *termistor){
    if(termistor == NULL || !termistor->is_configured) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = gpio_set_level(termistor->p_gpio, 0);
    return err;
}
