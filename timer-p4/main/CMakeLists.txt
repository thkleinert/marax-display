file(GLOB UI_SRCS
  ${CMAKE_CURRENT_LIST_DIR}/../src/ui/*.c
  ${CMAKE_CURRENT_LIST_DIR}/../src/ui/fonts/*.c)

idf_component_register(
  SRCS main.c board.c display.c net.c ota.c app.c bean_source.c open_beans.c open_beans_scan.c local_source.c camera.c
       machine_link.cpp timer_logic.cpp web.cpp ../src/shot_rules.c ../src/local_beans.c ../src/posix_tz.c ${UI_SRCS}
  INCLUDE_DIRS . ../src ../src/ui ..
  REQUIRES esp_lcd esp_driver_i2c esp_driver_ledc esp_driver_gpio esp_driver_uart esp_timer esp_wifi esp_netif
           esp_event esp_http_server esp_http_client mbedtls app_update nvs_flash esp_hw_support
           esp_driver_cam esp_driver_isp esp_driver_jpeg)
