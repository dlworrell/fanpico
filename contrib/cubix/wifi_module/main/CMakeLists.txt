idf_component_register(SRCS "main.c" "module_core.c" "module_net.c"
                       INCLUDE_DIRS "."
                       PRIV_REQUIRES esp_wifi esp_netif esp_event nvs_flash
                                     esp_driver_uart esp_driver_usb_serial_jtag lwip)
