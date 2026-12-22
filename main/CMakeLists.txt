idf_component_register(SRCS "main.c"
    PRIV_REQUIRES app_buzz app_display app_meter app_mic app_orient app_screen
        esp_iris esp_mosaico_app_recovery esp_mosaico_gsp_bundle esp_mosaico_gsp_iris
        nvs_flash log)
