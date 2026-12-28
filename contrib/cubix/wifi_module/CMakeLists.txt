# CUBIX K80 Wi-Fi module firmware (C21), ESP-IDF v5.4, ESP32-C3
# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(cubix_wifi_module)

# The allow-list filter runs as an lwIP input hook (main/module_hooks.h),
# injected into ESP-IDF's lwIP the way ESP-IDF's vlan_support example does.
idf_component_get_property(lwip lwip COMPONENT_LIB)
target_compile_options(${lwip} PRIVATE "-I${PROJECT_DIR}/main")
target_compile_definitions(${lwip} PRIVATE "-DESP_IDF_LWIP_HOOK_FILENAME=\"module_hooks.h\"")
