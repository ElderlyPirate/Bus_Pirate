# Code map — cross-group index (maintainer)

**Status:** maintainer-facing.  This is the single cross-group symbol index for
the grouped firmware and the host tooling: one row per source area, the main
entry symbols, and a pointer to the page that owns the detail.  User pages
carry no code references by policy; this page and `docs/core/` are where the
code lives.

Firmware paths are relative to `Firmware/`; repository, host and bootloader
paths are written from the repository root and are recognisable by their
leading directory.  Symbols only — **no line numbers** (they rot with any
edit).  A row is a starting point, not an inventory: follow the group into
`docs/core/` (core internals) or the matching function set before changing
behaviour.

## Core

| Area | Where |
|---|---|
| Terminal dispatcher | `core_system/proc_menu.c` — `serviceuser()` and the per-key `case` labels |
| Command-line editing | `core_system/proc_menu.c` — `handle_character()`, `handle_backspace()`, `handle_delete()`, `handle_escape_key()`, `handle_up_arrow()`, `handle_down_arrow()`, `load_user_macro()`, `update_binary_prefix()` |
| Value entry & parsing | `core_system/proc_menu.c` — `getint()`, `getint_with_spaces()`, `consumewhitechars()`, `getrepeat()`, `getnumbits()`, `getnumber()`, `getlong()`, `change_read_display()` |
| Mode switch & status | `core_system/proc_menu.c` — `changemode()`, `bp_change_mode()`, `set_display_mode()`, `set_baud_rate()`, `set_pullup_voltage()`, `convert_value()`, `switch_psu_on()`, `switch_psu_off()`, `print_version_info()`, `print_status_info()`, `print_pins_information()` |
| Numeric formatting & delays | `core_system/base.c` — `bp_write_formatted_integer()`, `bp_write_dec_word()`, `bp_write_dec_byte()`, `bp_write_dec_dword()`, `bp_write_dec_dword_friendly()`, `bp_write_voltage()`, `bp_delay_ms()`, `bp_delay_us()`, `bp_timer_microseconds()`, `bp_reset_board_state()` |
| Serial primitives | `core_system/base.h` — `user_serial_transmit_character()`, `user_serial_read_byte()`, `user_serial_ready_to_read()`, `user_serial_wait_transmission_done()` |
| Mode registry & callbacks | `core_system/core.c` — protocol table, `bp_current_protocol()`, `bp_protocol_by_index()`, null-callback defaults |
| USB CDC | `core_usb/cdc.c` — `initCDC()`, `getc_cdc()`, `putc_cdc()`, `CDC_Flush_In_Now()`, `getinbuf_cdc()`, `write_cdc()` |
| USB stack | `core_usb/usb_stack.c` — `usb_init()`, `usb_handler()`, `usb_handle_setup()` |
| Bitbang engine | `core_bitbang/bitbang.c` — `bitbang_setup()`, `bitbang_write_value()`, `bitbang_read_value()`, waiting-I2C helpers |
| Onboard EEPROM | `core_eeprom/onboard_eeprom.c` — `eeprom_initialize()`, `eeprom_test()` |
| Strings & help | `core_messages/messages.c` — `bp_message_write_buffer()`, `bp_message_write_line()`, `print_help()`, `agree()`; generated `messages_v4.s`, `messages_v4.h`, `messages_v3.s`, `messages_v3.h` |
| Limits & feature sets | `configuration.h` — `BUSPIRATEV3` / `BUSPIRATEV4` / `BP_CUSTOM_FEATURE_SET` blocks, `BP_ENABLE_*` switches, history/macro/buffer sizes; `core_system/main.c` — startup defaults |
| Board strings & VPU helpers | `core_system/base.h` — `BP_FIRMWARE_STRING`; `hardwarev4.h` / `hardwarev3.h` — `BP_VERSION_STRING`, VPU source helpers (`bp_enable_3v3_pullup` / `bp_enable_5v0_pullup`; empty no-ops on v3) |

The dispatcher's letter and symbol keys (digits select a mode; spaces and
commas are separators):

```
h ? i m b o v t T f g c C k K L l p P e = | ~ # $
a A @ W w d D & % s S O < ( " [ { ] } r
/ \ - _ . ^ !
```

## Capabilities

| Area | Where |
|---|---|
| ADC | `capability_adc/adc.c` — `bp_read_adc()`, `bp_adc_probe()`, `bp_adc_continuous_probe()`; ownership/refusal gate in `core_system/base.c` — `bp_adc_foreground_available()`, `bp_adc_check_foreground()` |
| AUX pin control | `capability_aux/aux_pin.c` — `bp_aux_pin_set_low()`, `bp_aux_pin_set_high()`, `bp_aux_pin_read()`, `bp_aux_pin_state_get()`, `bp_aux_pin_set_change_notification()`, `bp_aux_pin_reset_state()` |
| PWM, servo and frequency | `capability_aux/aux_pin.c` — `bp_pwm_setup()`, `bp_servo_setup()`, `bp_frequency_counter_setup()`, `bp_update_pwm()`, `bp_update_duty_cycle()`, `bp_measure_frequency()` |
| Self-test | `capability_selftest/selftest.c` — `perform_selftest()`; `protocol_binary/binary_io.c` — `binary_io_self_test()` |
| SMPS | `capability_smps/smps.c` — `smps_start()`, `smps_stop()`, `smps_adc()`, `_ADC1Interrupt()`; reached from `protocol_binary/binary_io.c` (`0xF0`–`0xFF`) |
| LCD setup and register selection | `capability_hd44780/hd44780.c` — `LCDsetup()`, `LCDsetup_exc()`, `LCDwrite()`, `LCDstart()`, `LCDstop()`, `LCDmacro()`, `LCDpins()`, `hd44780_cleanup()`, `HD44780_Reset()`, `HD44780_Init()` |
| LCD transfer helpers | `capability_hd44780/hd44780.c` — `HD44780_WriteByte()`, `HD44780_WriteNibble()`, `HD44780_SPIwrite()`, local `hd44780_spi_write_byte()`; selected by `BP_ENABLE_HD44780_SUPPORT`; registered in `core_system/core.c` (`"LCD"` entry, cleanup `hd44780_cleanup`, weak fallback `spi_disable_interface`) |

## Protocols

| Area | Where |
|---|---|
| 1-Wire | `protocol_wire/1wire.c` — `onewire_setup_prepare()`, `onewire_setup_execute()`, `onewire_reset()`, `perform_bus_reset()`, `onewire_run_macro()`, `perform_device_search()`, `lookup_device_model()`, `binary_io_enter_1wire_mode()` |
| 2-Wire | `protocol_wire/raw2wire.c` — `raw2wire_setup_prepare()`, `raw2wire_setup_execute()`, `raw2wire_start()`, `raw2wire_stop()`, `trigger_atr()`, `read_atr_header()` |
| 3-Wire | `protocol_wire/raw3wire.c` — `raw3wire_setup_prepare()`, `raw3wire_setup_execute()`, `raw3wire_start()`, `raw3wire_stop()`, `setup_raw3wire()` |
| Raw-wire binary (`RAW1`) | `protocol_binary/binary_io.c` — `binary_io_raw_wire_mode_handler()`, `handle_wire_generic_command()`, `handle_bulk_byte_transfer()`, `handle_bulk_clock_ticks_advance()`, `handle_bulk_bit_transfer()`, `handle_configure_peripherals()`, `handle_set_pullup()`, `handle_set_speed()`, `handle_configuration()`, `handle_wait_command()` |
| SPI | `protocol_spi/spi.c` — `spi_setup()`, `spi_setup_prepare()`, `spi_setup_execute()`, `spi_start()`, `spi_stop()`, `spi_write()`, `spi_read()`, `spi_write_byte()`, `spi_run_macro()`, `spi_disable_interface()` |
| I2C | `protocol_i2c/i2c.c` — `i2c_setup_prepare()`, `i2c_setup_execute()`, `i2c_start()`, `i2c_stop()`, `i2c_write()`, `i2c_read()`, `i2c_macro()`, `hardware_i2c_abort()` |
| UART terminal | `protocol_uart/uart.c` — `uart_setup_prepare()`, `uart_setup_execute()`, `uart_get_baud_rate()`, `uart_write()`, `uart_read()`, `uart_run_macro()`, `binUART()` |
| UART2 driver | `protocol_uart/uart2.c` — `uart2_enable()`, `uart2_tx()`, `uart2_rx()`, `uart2_set_single_wire()`, `uart2_rx_pending()`, `uart2_rx_flags()`, `uart2_rx_overrun_count()` |
| DIO | `protocol_dio/dio.c` — `dio_setup_prepare()`, `dio_write()`, `dio_read()`, `dio_cleanup()` (strong hook; weak core fallback in `core_system/core.c`); shared pin helpers in `protocol_binary/binary_io.c` — `bitbang_pin_state_get()`, `bitbang_pin_direction_set()`, `bitbang_pin_state_set()` |
| Keyboard | `protocol_keyboard/pc_at_keyboard.c` — `pc_at_keyboard_prepare()`, `pc_at_keyboard_execute()`, `read_scancode()`, `read_byte()`, `read_bit()`, `write_bit()`, `write_byte()`, `keyboard_wait_clock_change()`, `handle_scancode()`, `pc_at_keyboard_run_macro()` |
| JTAG TAP engine | `protocol_jtag/jtag.c` — `jtag()`, `jtag_setup()`, `jtag_reset()`, `jtag_set_state()`, `jtag_leave_state()` |
| OpenOCD adapter | `tool_openocd/openocd.c` — `binOpenOCD()`, `binOpenOCDPinMode()`, `binOpenOCDHandleFeature()`; v3 assembly path `tool_openocd/openocd_asm.s` |
| XSVF player | `tool_xsvf/micro.c` — `xsvfRun()`, `xsvfDoXCOMMENT()`, `xsvfDoXSIR()`, `xsvfGotoTapState()`, `xsvfShiftOnly()`; `tool_xsvf/lenval.c` — `addVal()`, `readVal()` |
| XSVF port layer | `tool_xsvf/ports.c` — `xsvf_setup()`, `setPort()`, `readByte()`, `xsvf_wait_byte()`, `waitTime()` |
| Binary layer & SUMP entry | `protocol_binary/binary_io.c` — `enter_binary_bitbang_mode()`, `handle_bitbang_command()`, return `0x0F`; `protocol_sump/sump.c` — `enter_sump_mode()`, reset and exit bytes |

## Tools and programmers

| Area | Where |
|---|---|
| BASIC | `tool_basic/basic.c` — `interpreter()`, `assign()`, `handle_special_token()`, `get_token()`, `bp_basic_enter_interactive_interpreter()` |
| PIC (ICSP) | `programmer_pic/pic.c` — `pic_setup_prepare()`, `pic_setup_execute()`, `pic_write()`, `pic_read()`, `pic_start()`, `pic_stop()`, `pic_run_macro()`, `pic_cleanup()`, `pic_reset_mode_state()`, `pic_set_display_width()`, `binary_io_enter_pic_mode()` |
| PIC binary raw-wire | `protocol_binary/binary_io.c` — raw-wire `0xAx` handlers (`handle_pic_command*()`, `pic614_*()`, `pic416_*()`, `pic424_*()`) |
| AVRISP-MKII | `programmer_avrisp/` — `avrisp_v2_process_command()` (`avrisp_v2.c`), `avrisp_usb_run()` / `avrisp_usb_configure_endpoints()` (`avrisp_mkii.c`), `avrisp_isp_transfer_byte()` (`avrisp_isp.c`), `avrisp_xprog_send_byte()`, `avrisp_xmega_enable_pdi()`, `avrisp_tiny_enable_tpi()` |
| Build version | `Makefile` — `VERSION` (git short hash baked into the banner) |

## CMSIS-DAP / SWD (v4 personality)

The personality is entered from `protocol_binary/binary_io.c` (`0x0A`,
`BITBANG_COMMAND_CMSIS_DAP_USB`).  The **imported Free-DAP core** is
`programmer_cmsis_dap/dap/dap.c` + `dap.h` (BSD-3-Clause, unmodified); it is
compiled through `programmer_cmsis_dap/dap/dap_build.c`, not listed directly in
the Makefile.  Every Bus Pirate addition is in the wrapper files below.

| Area | Where |
|---|---|
| Entry and request loop | `programmer_cmsis_dap/cmsis_dap.c` — `cmsis_dap_enter()`, `cmsis_dap_wait_configured()`, `cmsis_dap_timed_out()`; `0x0A` dispatch in `protocol_binary/binary_io.c` |
| Public wrapper | `programmer_cmsis_dap/dap_core.c` — `dap_core_init()`, `dap_core_process()`, `dap_core_should_exit()`, `dap_core_shutdown()`, `dap_internal_process_one()`, `dap_core_delay()`, `dap_core_swj_pins()`, `dap_core_scale_clock()`, `dap_core_swj_sequence_256()` |
| Atomic commands | `programmer_cmsis_dap/dap_queue.c` — `dap_queue_handle_block()`, `dap_expected_request_length()`, `dap_queue_run_block()` |
| SWO command/ring | `programmer_cmsis_dap/dap_swo.c` — `dap_swo_process()`, `dap_swo_init()`, `dap_swo_shutdown()`, `dap_swo_rx_byte()`, `dap_swo_rx_error()`, `dap_swo_rx_overrun()` |
| SWO hardware | `programmer_cmsis_dap/dap_swo_hw.c` — `dap_swo_hw_baudrate()`, `dap_swo_hw_start()`, `dap_swo_hw_stop()`, `dap_swo_rx_isr()`; UART2 takeover in `protocol_uart/uart2.c` — `uart2_swo_start()`, `uart2_swo_stop()` |
| Pin map and PHY | `programmer_cmsis_dap/dap_config.h` — `DAP_CONFIG_*`, `bp_cmsis_dap_pins_release()`, `bp_cmsis_dap_reset_target()` |
| USB bulk transport | `programmer_cmsis_dap/usb_cmsis_dap.c` — `usb_cmsis_dap_switch_to_dap()`, `usb_cmsis_dap_restore_cdc()`, `usb_cmsis_dap_configure_endpoints()`, `usb_cmsis_dap_read_request()`, `usb_cmsis_dap_send_response()`, `usb_cmsis_dap_flush_response()` |
| Imported core | `programmer_cmsis_dap/dap/dap.c` — `dap_init()`, `dap_process_request()`, `dap_filter_request()`, `dap_is_buf_error()`; build shim `dap/dap_build.c` |
| Native test | `tests/test_cmsis_dap.py` — mock config and simulated target; see [swd-testing.md](swd-testing.md) |

The boundary rule: the core is not edited; extensions and workarounds live in
`dap_core.c`, `dap_queue.c`, `dap_swo.c` or the USB module.  The design is in
[swd-architecture.md](swd-architecture.md); the module licence split is in
[swd-architecture.md](swd-architecture.md) §Licensing boundary.

## Host frontend and development

| Area | Where |
|---|---|
| CLI and error mapping | `scripts/bp/src/bp/cli.py` — `cli`, `main`, `BusPirateGroup`; `scripts/bp/src/bp/errors.py` — `BpError` and the exit-code classes |
| Serial and port boundaries | `scripts/bp/src/bp/transport.py` — `Transport`; `scripts/bp/src/bp/ports.py` — `list_serial_ports()`, `SerialPortInfo`, `BusPiratePortKind` |
| Protocol sessions | `scripts/bp/src/bp/protocol/` — `bbio.py`, `raw_wire.py`, `i2c.py`, `spi.py`, `uart.py`, `onewire.py`, `xsvf.py` |
| Command services | `scripts/bp/src/bp/commands/` — `version.py`, `ports.py`, `bbio.py`, `raw_wire.py`, `i2c.py`, `spi.py`, `uart.py`, `onewire.py`, `script.py`, `eeprom.py`, `lcd.py`, `xsvf.py` |
| Configuration and types | `scripts/bp/src/bp/config.py`, `scripts/bp/src/bp/types.py`, `scripts/bp/src/bp/hextext.py` |
| Host frontend tests | `scripts/bp/tests/` — `test_cli.py`, `test_config.py`, `test_ports.py`, `test_transport.py`, `test_types.py`, `test_protocol/`, `test_commands/` |
| Firmware build | `Firmware/Makefile` — `BP_VERSION`, `CFLAGS`, `FLAG_STAMP`, `SOURCES`, `OBJECTS`; `Firmware/configuration.h` — feature blocks |
| Message generation | `tools/packstrings/packstrings.py` — `get_messages()`, generated `.s`/`.h`; `Firmware/core_messages/` |
| Bootloaders | `Bootloaders/v3/p24qp.s` — `__reset`, `Receive`, `Commit`, `finalize`; `config.c`; `v3/host/p24qp.py` — `PIC24F_Prog`, `BootloaderCMD`, `WriteFlash`, `Program`; `Bootloaders/v4/dfu.c` — `dfu_setup`, `dfu_poll`, `dfu_received`; `main.c` — `main`; `flash.c` — `flash_erase`, `flash_program`, `flash_read`; `usb_stack.c`; `host/dfu_image.py` — `payload`, `build`, `verify_upload`; `firmware-upgrade/host/src/bp_bootloader_migrate/` — `cli`, `ds30`, `p24qp`, `v3`, `v4`, `restore` |
| Native tests | `tests/test_*.py` — see [tests.md](tests.md) |

## Depth

| Page | Owns |
|---|---|
| [../core/system.md](../core/system.md) | boot/main flow, dispatcher, registry, shared state, reset paths |
| [../core/usb.md](../core/usb.md) | USB stack, control transfers, endpoint model, CDC data path |
| [../core/bitbang.md](../core/bitbang.md) | pin/clock primitives, profiles, stretch timeout |
| [../core/messages.md](../core/messages.md) | catalogs, program-memory reader, help, `agree()` |
| [../core/eeprom.md](../core/eeprom.md) | onboard EEPROM driver |
| [../core/README.md](../core/README.md) | layering and boundary rules for every group above |
| [swd-architecture.md](swd-architecture.md) | CMSIS-DAP v2 SWD/SWO personality, Free-DAP absorption and build wiring |
| [swd-testing.md](swd-testing.md) | SWD native simulation, host batteries and bench helpers |
| [swd-verification.md](swd-verification.md) | SWD audit, bench evidence and limits |

Related: `docs/SPEC.md` (capability matrix),
[shared-machinery.md](shared-machinery.md) (shared helper contract),
[building.md](building.md) (build, feature sets, tests),
[tooling.md](tooling.md) (host frontend).
