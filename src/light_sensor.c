#include "light_sensor.h"

#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_err.h"

#include "config.h"

#define LIGHT_ADC_UNIT  ADC_UNIT_1
#define LIGHT_ATTEN     ADC_ATTEN_DB_12
#define LIGHT_BITWIDTH  ADC_BITWIDTH_12
#define LIGHT_SAMPLES   32

static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_cali;

void light_sensor_init(void)
{
    const adc_oneshot_unit_init_cfg_t unit_cfg = { .unit_id = LIGHT_ADC_UNIT };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit_cfg, &s_adc));

    const adc_oneshot_chan_cfg_t channel_cfg = { .atten = LIGHT_ATTEN, .bitwidth = LIGHT_BITWIDTH };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(s_adc, LIGHT_ADC_CHANNEL, &channel_cfg));

    const adc_cali_curve_fitting_config_t cali_cfg = {
        .unit_id  = LIGHT_ADC_UNIT,
        .chan     = LIGHT_ADC_CHANNEL,
        .atten    = LIGHT_ATTEN,
        .bitwidth = LIGHT_BITWIDTH,
    };
    ESP_ERROR_CHECK(adc_cali_create_scheme_curve_fitting(&cali_cfg, &s_cali));
}

int light_sensor_read_mv(void)
{
    int sum_mv = 0;
    for (int i = 0; i < LIGHT_SAMPLES; i++) {
        int mv = 0;
        ESP_ERROR_CHECK(adc_oneshot_get_calibrated_result(s_adc, s_cali, LIGHT_ADC_CHANNEL, &mv));
        sum_mv += mv;
    }
    return sum_mv / LIGHT_SAMPLES;
}
