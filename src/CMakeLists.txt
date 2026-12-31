idf_component_register(
    SRCS
        "main.c"
        "app_calculator.c"
        "app_encoder_servo.c"
        "app_light_servo.c"
        "app_safe.c"
        "button.c"
        "buzzer.c"
        "console.c"
        "encoder.c"
        "light_sensor.c"
        "relay.c"
        "servo.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_adc esp_driver_gpio esp_driver_ledc esp_driver_pcnt
)
