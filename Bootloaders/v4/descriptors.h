/* DFU 1.1 tables 4.1/4.2/4.3; original Apache-2.0. */
#ifndef DESCRIPTORS_H
#define DESCRIPTORS_H
#define DFU_ATTRIBUTES 0x0Fu
static const uint8_t dfu_device_descriptor[]={18,1,0,2,0,0,0,64,0xD8,4,0xFF,0xFA,0,5,1,2,3,1};
static const uint8_t dfu_config_descriptor[]={9,2,27,0,1,1,0,0x80,100,9,4,0,0,0,0xFE,1,2,0,9,0x21,DFU_ATTRIBUTES,0,0,0,1,0x10,1};
static const uint8_t functional[]={9,0x21,DFU_ATTRIBUTES,0,0,0,1,0x10,1};
static const uint8_t dfu_strings[]={4,3,9,4,6,3,'B',0,'P',0,8,3,'D',0,'F',0,'U',0,18,3,'B',0,'P',0,'4',0,'D',0,'F',0,'U',0,'5',0,'0',0};
static const uint8_t windows_string[]={18,3,77,0,83,0,70,0,84,0,49,0,48,0,48,0,32,0};
static const uint8_t windows_compat[]={40,0,0,0,0,1,4,0,1,0,0,0,0,0,0,0,0,1,87,73,78,85,83,66,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
static const uint8_t windows_properties[]={142,0,0,0,0,1,5,0,1,0,132,0,0,0,1,0,0,0,40,0,68,0,101,0,118,0,105,0,99,0,101,0,73,0,110,0,116,0,101,0,114,0,102,0,97,0,99,0,101,0,71,0,85,0,73,0,68,0,0,0,78,0,0,0,123,0,66,0,53,0,55,0,65,0,70,0,49,0,53,0,52,0,45,0,51,0,69,0,65,0,65,0,45,0,52,0,57,0,55,0,52,0,45,0,65,0,53,0,65,0,52,0,45,0,67,0,66,0,49,0,68,0,55,0,69,0,54,0,56,0,51,0,48,0,67,0,52,0,125,0,0,0};
#endif
