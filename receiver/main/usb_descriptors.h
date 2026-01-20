#pragma once

#include "tusb.h"

// ID for the report
enum {
    REPORT_ID_KEYBOARD = 1,
    REPORT_ID_MOUSE,
    REPORT_ID_CONSUMER_CONTROL,
    REPORT_ID_GAMEPAD,
    REPORT_ID_COUNT
};

// String descriptor count
#define STRING_DESC_ARR_SIZE 4

// Exported descriptors for tinyusb_driver_install
extern tusb_desc_device_t const desc_device;
extern char const* string_desc_arr[STRING_DESC_ARR_SIZE];
extern uint8_t const desc_configuration[];
extern uint8_t const desc_hid_report[];



