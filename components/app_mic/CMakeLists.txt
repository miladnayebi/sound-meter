idf_component_register(SRCS "app_mic.c"
    INCLUDE_DIRS "include"
    REQUIRES app_level
    PRIV_REQUIRES esp-mosaico-bsp freertos log)
