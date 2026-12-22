cmake_minimum_required(VERSION 3.20)
project(meter_backend LANGUAGES C)

if(NOT ESP_GSP_COMPONENT_DIR AND DEFINED ENV{ESP_GSP_COMPONENT_DIR})
    set(ESP_GSP_COMPONENT_DIR "$ENV{ESP_GSP_COMPONENT_DIR}")
endif()
if(NOT ESP_GSP_COMPONENT_DIR)
    get_filename_component(candidate
        "${CMAKE_CURRENT_LIST_DIR}/../../../managed_components/espressif__esp-gsp" ABSOLUTE)
    if(EXISTS "${candidate}/tools/sim_bridge/CMakeLists.txt")
        set(ESP_GSP_COMPONENT_DIR "${candidate}")
    endif()
endif()
if(NOT EXISTS "${ESP_GSP_COMPONENT_DIR}/tools/sim_bridge/CMakeLists.txt")
    message(FATAL_ERROR
        "Install espressif/esp-gsp first (idf.py reconfigure), or set ESP_GSP_COMPONENT_DIR")
endif()

add_subdirectory("${ESP_GSP_COMPONENT_DIR}/tools/sim_bridge" sim_bridge)
gsp_add_backend(meter_backend
    SOURCES ../app_meter.c ../app_meter_history.c ../app_meter_settings.c platform_pc.c
            ../../app_level/app_level.c
    INCLUDE_DIRECTORIES ../include .. ../../app_level/include
    SCENES ../ui/main.json)
foreach(target meter_backend meter_backend_module meter_backend_backend)
    if(TARGET ${target})
        target_link_libraries(${target} PRIVATE m)     # log10f, sin in the level math
    endif()
endforeach()
