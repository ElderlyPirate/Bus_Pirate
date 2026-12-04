# SPDX-FileCopyrightText: 2026 Bus Pirate contributors
# SPDX-License-Identifier: Apache-2.0
"""Production UART setup/dispatch regressions with deterministic host input.

These native checks do not model PIC24 UART timing or replace the live batteries.
"""
import argparse
from pathlib import Path
import re
import subprocess

from test_core_system import function

ROOT = Path(__file__).resolve().parents[2]

PREFIX = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
@UART_BAUD_IMPLEMENTATION@
#define ON 1
#define OFF 0
#define YES 1
#define NO 0
#define FCY 16000000UL
#define UART2_9_N 3
#define BP_COMMAND_BUFFER_SIZE 256
#define CMDLENMSK 255
static struct { unsigned speed, command_error, numbits, int16; unsigned high_impedance:1; } mode_configuration;
static char cmdbuf[256];
static unsigned cmdstart, prompts, header;
static bool setup_defaults_mode;
static bool half_normal_prompts;
static unsigned header_hiz;
static uint16_t U2BRG;
static struct { unsigned UARTEN, BRGH; } U2MODEbits;
static struct { unsigned OERR, UTXBF; } U2STAbits, U1STAbits;
static uint16_t U2TXREG, U1TXREG;
static const uint8_t *input;
static unsigned input_left, output_count;
static uint8_t output[128];
static unsigned setups;
static unsigned tx_calls, button_polls, board_resets;
static void bp_reset_board_state(void) {++board_resets;}
static unsigned baud_calls;
static bool mapped, single_wire;
static uint16_t configured_brg;
static uint8_t configured_brgh;
static void consumewhitechars(void) { while (cmdbuf[cmdstart]==' ') ++cmdstart; }
static int getnumber(int def, int min, int max, int exit) {
  if(setup_defaults_mode)return def;
  (void)exit; ++prompts; assert(def>=min && def<=max);
  return half_normal_prompts && (prompts==5 || prompts==6) ? 2 : def;
}
static unsigned long getlong(unsigned long def, unsigned long min, unsigned long max, int exit) {
  (void)exit; ++prompts; assert(min>=62 && def>=min && def<=max); return def;
}
static void UARTsettings(void) { ++header; header_hiz=mode_configuration.high_impedance; }
static bool uart2_rx_ready(void) { return false; }
static bool getInReady(void) { return true; }
static uint8_t uart2_rx_pending(void) { return 0; }
static uint16_t uart2_rx(void) { assert(0); return 0; }
static void uart2_set_single_wire(bool b) { single_wire=b; }
static void uart2_setup(uint16_t b, bool o, bool i, uint8_t d, bool s) {
  (void)o; (void)i; (void)d; (void)s; ++setups; U2BRG=configured_brg=b; U2MODEbits.BRGH=configured_brgh=1; mapped=true;
}
static void uart2_setup_plan(const bp_uart_baud_result_t *p, bool o, bool i, uint8_t d, bool s) {
  uart2_setup(p->brg,o,i,d,s);U2MODEbits.BRGH=configured_brgh=p->brgh;
}
static void uart2_enable(void) { U2MODEbits.UARTEN=1; }
static void uart2_disable(void) { mapped=single_wire=false; U2MODEbits.UARTEN=0; }
static void uart2_tx(uint16_t c) { (void)c; ++tx_calls; }
static uint16_t uart2_rx_overrun_count(void) { return 0; }
static uint8_t uart2_rx_flags(void) { return 0; }
static bool uart2_tx_complete(void) { return true; }
static void bp_disable_mode_led(void) {}
static uint32_t uart_get_baud_rate(bool quiet) { (void)quiet; ++baud_calls; return 9600; }
static bool agree(void) { return true; }
static unsigned BP_LEDMODE;
static uint16_t U1BRG;
static bool user_serial_ready_to_read(void) { assert(input_left); return true; }
static uint8_t user_serial_read_byte(void) { assert(input_left); --input_left; return *input++; }
static void user_serial_transmit_character(uint8_t c) { assert(output_count<sizeof(output)); output[output_count++]=c; }
static void bp_binary_io_peripherals_set(uint8_t c) { (void)c; }
static uint8_t bp_binary_io_pullup_control(uint8_t c) { (void)c; return 1; }
static void handle_wait_command(uint8_t c) { (void)c; }
static void bp_write_line(const char *text) { (void)text; }
static void uart_programming_run(bool single) { (void)single; }
static void uart_programming_report(void) {}
#define BP_BUTTON_ISDOWN() (++button_polls>1)
#define LOW 0
#define INPUT 1
#define OUTPUT 0
static unsigned FTDI_CTS_DIR,FTDI_RTS_DIR,BP_CS_DIR,BP_CLK_DIR,BP_CLK,FTDI_RTS,FTDI_CTS,BP_CS;
#define bpBR ((void)0)
#define REPORT_IO_SUCCESS() user_serial_transmit_character(1)
#define REPORT_IO_FAILURE() user_serial_transmit_character(0)
'''

PREFIX = PREFIX.replace('@UART_BAUD_IMPLEMENTATION@', '#include "' +
                        (ROOT / 'Firmware/core_system/uart_baud.c').as_posix() + '"')

SETUP_TEST = r'''
static void load(const char *s) {
 strcpy(cmdbuf,s);cmdstart=prompts=header=0;mode_configuration.command_error=0;U2BRG=123;setups=0;
}
int main(void) {
 const char *valid[]={"5 1 1 1 2 1","   5   1 1 1 2  ","0x5 0b1 1 1 2 1"};
 for(unsigned i=0;i<3;++i){load(valid[i]);uart_setup_prepare();
  assert(!prompts && header==1 && mode_configuration.speed==4 && U2BRG==123 && !setups);
  assert(uart_settings.plan.requested_baud==9600 && uart_settings.plan.brg==416 && uart_settings.plan.brgh);
 }
 load("10 1 1 1 2 1");uart_setup_prepare();
 assert(!prompts && mode_configuration.speed==9 && uart_settings.plan.requested_baud==31250 && !uart_settings.plan.brgh && uart_settings.plan.brg==31);
 load("10 9600 1 1 1 2 1");unsigned resets=board_resets;uart_setup_prepare();
 assert(!prompts && mode_configuration.command_error && board_resets==resets+1 && U2BRG==123 && !setups);
 load("5 1 1 1 2 2");uart_setup_prepare();assert(uart_settings.half_duplex && mode_configuration.high_impedance);
 load("5 1 1 2 1 2");uart_setup_prepare();assert(prompts && !uart_settings.half_duplex);
 load("0");half_normal_prompts=true;uart_setup_prepare();half_normal_prompts=false;
 assert(prompts==6 && uart_settings.half_duplex && mode_configuration.high_impedance);
 const char *wrapped=" 5 1 1 1 2 ";load(wrapped);memset(cmdbuf,0,sizeof(cmdbuf));
 for(unsigned i=0;i<=strlen(wrapped);++i){cmdbuf[(250+i)&CMDLENMSK]=wrapped[i];}cmdstart=250;
 uart_setup_prepare();assert(!prompts && cmdstart==((250+strlen(wrapped))&CMDLENMSK));
 load(" 5 1 1 1 2 2");char saved[256];memcpy(saved,cmdbuf,256);setup_defaults_mode=true;
 uart_setup_prepare();setup_defaults_mode=false;
 assert(cmdstart==0 && !memcmp(saved,cmdbuf,256) && !prompts && header==1 && mode_configuration.speed==0 && mode_configuration.high_impedance);
 puts("PASS terminal fixed presets, no UART register mutation during prepare, normal/shared framing, whitespace/wrap and non-consuming defaults; no custom/raw programming path");
}
'''

BINARY_TEST = r'''
static void removed_uart_entry(void) {
 switch(3) {case 3: @UART_CASE@ }
}
int main(void) {
 for(unsigned i=0;i<16;++i) {
  U2BRG=0x1234;U2MODEbits.UARTEN=1;setups=tx_calls=output_count=0;
  removed_uart_entry();assert(output_count==1 && output[0]==0 && !setups && !tx_calls && U2BRG==0x1234 && U2MODEbits.UARTEN);
 }
 puts("PASS removed ART1 command NACKs without reset/UART/pin side effects; no identifier or legacy fallback");
}
'''

BRIDGE_TEST = r'''
int main(void) {
 for(unsigned macro=1;macro<=3;++macro) {
  U2MODEbits.UARTEN=1;unsigned before=board_resets;tx_calls=0;
  uart_run_macro(macro);assert(!U2MODEbits.UARTEN && board_resets==before+1 && !tx_calls);
 }
 puts("PASS removed legacy raw bridges/monitor retire to HiZ without transmitting; new owner is the only programming entry");
}
'''

COMMON_TEST = r'''
int main(void) {
  for(unsigned i=0;i<sizeof(UART_COMMON_BAUD_RATES)/sizeof(*UART_COMMON_BAUD_RATES);++i)
    assert(uart_get_closest_common_rate(UART_COMMON_BAUD_RATES[i])==UART_COMMON_BAUD_RATES[i]);
  assert(uart_get_closest_common_rate(150000)==128000);
  assert(uart_get_closest_common_rate(192000)==128000);
  assert(uart_get_closest_common_rate(192001)==256000);
  assert(uart_get_closest_common_rate(256001)==0);
  assert(uart_get_closest_common_rate(31250)==31250);
  assert(uart_get_closest_common_rate(31936)==31250);
  assert(uart_get_closest_common_rate(30025)==28800);
  assert(uart_get_closest_common_rate(30026)==31250);
  assert(uart_get_closest_common_rate(34825)==31250);
  assert(uart_get_closest_common_rate(34826)==38400);
  puts("PASS common-rate endpoints, MIDI measured estimate/tie boundaries, upper interval and out-of-range detection");
}
'''

RESTORE_TEST = r'''
int main(void) {
 mode_configuration.speed=4;uart_settings.half_duplex=1;uart_setup_execute();
 assert(mapped && single_wire && U2BRG==416 && configured_brgh);
 unsigned before=setups;uart_run_macro(4);assert(setups==before+1 && mapped && single_wire && mode_configuration.speed==4);
 uart_settings.databits_parity=3;uart_setup_execute();assert(mode_configuration.numbits==9 && mode_configuration.int16);
 uart_settings.databits_parity=0;uart_setup_execute();assert(mode_configuration.numbits==8 && !mode_configuration.int16);
 for(unsigned hd=0;hd<2;++hd)for(unsigned enabled=0;enabled<2;++enabled) {
  mode_configuration.speed=9;uart_settings.half_duplex=hd;uart_setup_execute();if(!enabled)uart2_disable();
  before=setups;uart_run_macro(4);assert(setups==before+enabled && U2MODEbits.UARTEN==enabled);
  assert(U2BRG==31 && !configured_brgh && mode_configuration.speed==9);
 }
 puts("PASS passive measurement restores the same fixed terminal preset, duplex and word width; never selects a programming rate or fallback");
}
'''

DETECTION_PREFIX = r'''
#define HIGH 1
#define INPUT 1
#define _T4CON_T32_POSITION 3
static union { uint16_t value; struct { unsigned pad:15,TON:1; } bits; } t4, t5;
#define T4CON t4.value
#define T5CON t5.value
#define T4CONbits t4.bits
#define T5CONbits t5.bits
static struct { unsigned T4IE,T5IE; } IEC1bits;
static uint16_t TMR5HLD,TMR5,PR4,PR5,timer_low;
static unsigned BP_MOSI_DIR,BP_MISO_DIR;
static uint32_t clock_ticks,origin;
static unsigned waveform,cancel,reads,mosi_reads,miso_reads;
static unsigned timestamp_reads, interrupt_delay;
static unsigned pulse_ticks=1600, overflow_messages;
#undef MSG_UART_BAUD_OVERFLOW
#define MSG_UART_BAUD_OVERFLOW (++overflow_messages)
static bool rx_pin(bool mosi) {
  ++reads;if(mosi)++mosi_reads;else ++miso_reads;
  clock_ticks+=(waveform==1 || waveform==3)?16:16000;
  return waveform==1 || waveform==3 ? ((clock_ticks/(waveform==3?416:pulse_ticks))&1)^uart_settings.receive_polarity : waveform==2;
}
#define BP_MOSI rx_pin(true)
#define BP_MISO rx_pin(false)
static uint16_t *timer_read(void) {
  if(T4CONbits.TON && waveform==3) {
    ++timestamp_reads;
    if(timestamp_reads==1 || timestamp_reads==19)clock_ticks+=interrupt_delay;
  }
  if(T4CONbits.TON) {timer_low=(uint16_t)clock_ticks;TMR5HLD=clock_ticks>>16;}
  return &timer_low;
}
#define TMR4 (*timer_read())
static uint32_t bp_timer_microseconds(void) { return (origin+clock_ticks/16)&0x7FFFFFFF; }
static bool detection_host_ready(void) { return cancel && reads>256; }
#define user_serial_ready_to_read detection_host_ready
static void bp_write_dec_dword(uint32_t n) { (void)n; }
'''

DETECTION_TEST = r'''
static void reset(unsigned shape) {
  T4CON=0x20;T5CON=0;timer_low=123;TMR5=456;PR4=789;PR5=1011;
  waveform=shape;clock_ticks=reads=mosi_reads=miso_reads=cancel=0;
  timestamp_reads=0;
  pulse_ticks=1600;overflow_messages=0;
}
static void restored(void) {
  assert(T4CON==0x20 && timer_low==123 && TMR5==456 && PR4==789 && PR5==1011);
}
int main(void) {
#ifdef HAVE_SAMPLE_CLUSTER
  uint32_t quantized[]={141,129,141,141,141,129,141,141};
  assert(uart_baud_sample_ticks(quantized,8)==138);
  uint32_t isolated[]={345,416,417,417,416,900};
  assert(uart_baud_sample_ticks(isolated,6)==417);
  uint32_t mixed[]={1248,416,832,416,1248,416};
  assert(uart_baud_sample_ticks(mixed,6)==416);
  uint32_t sparse[]={100,200};
  assert(!uart_baud_sample_ticks(sparse,2));
#ifdef BUSPIRATEV3
  uint32_t single_wire_quantized[]={100,113,113};uart_settings.half_duplex=1;
  assert(uart_baud_sample_ticks(single_wire_quantized,3)==109);
#endif
#endif
  for(unsigned hd=0;hd<2;++hd)for(unsigned inv=0;inv<2;++inv) {
    reset(1);uart_settings.half_duplex=hd;uart_settings.receive_polarity=inv;
    uint32_t baud=uart_get_baud_rate(true);assert(baud>=9800 && baud<=10200);
    assert(hd?(!miso_reads && mosi_reads):(!mosi_reads && miso_reads));restored();
  }
  for(unsigned shape=0;shape<3;shape+=2) {
    reset(shape);origin=0x7FFFF000;
    assert(!uart_get_baud_rate(false));assert(clock_ticks>=80000000);restored();
  }
  reset(2);cancel=1;uint8_t key='x';input=&key;input_left=1;
  assert(!uart_get_baud_rate(false) && !input_left);restored();
  reset(1);T5CONbits.TON=1;assert(!uart_get_baud_rate(true) && !reads && T5CONbits.TON);
  reset(1);IEC1bits.T5IE=1;assert(!uart_get_baud_rate(true) && !reads);IEC1bits.T5IE=0;
  reset(1);pulse_ticks=80;
  assert(uart_get_baud_rate(false)==200000 && overflow_messages==1);restored();
  reset(1);pulse_ticks=80;
  assert(uart_get_baud_rate(true)==200000 && !overflow_messages);restored();
  puts("PASS RA-4: verbose150000 boundary warns but preserves high estimates; quiet path returns the estimate");
  for(unsigned hd=0;hd<2;++hd)for(unsigned inv=0;inv<2;++inv)
  for(unsigned delay=0;delay<=192;delay+=16) {
    uart_settings.half_duplex=hd;uart_settings.receive_polarity=inv;
    reset(3);interrupt_delay=delay;
    uint32_t baud=uart_get_baud_rate(true);
    printf("detector late-edge ticks=%u estimate=%lu\n",delay,(unsigned long)baud);fflush(stdout);
    assert(baud>=34560 && baud<=42240);restored();
  }
  puts("PASS detection: full/shared RX pins, both polarities, static-line timeout with 31-bit wrap, host cancel, timer ownership and restoration");
}
'''

BAUD_TEST = r'''
int main(void) {
 bp_uart_baud_result_t p, oracle;
 uint32_t worst;
 const bp_uart_baud_policy_t nominal={10000,0};
 assert(!uart_plan_baud(0,&p) && !uart_plan_baud(1,&p) && !uart_plan_baud(4000001,&p));
 assert(!uart_plan_baud(460800,&p) && !uart_plan_baud(921600,&p));
 assert(uart_plan_baud(115200,&p) && p.brgh==1 && p.brg==34);
 const uint32_t exact[]={250000,500000,1000000};
 for(unsigned i=0;i<3;++i)assert(uart_plan_baud(exact[i],&p) && !p.brgh && p.brg==((4u>>i)-1));
 for(uint32_t baud=62;baud<=999999;++baud) {
   bool accepted=uart_plan_baud(baud,&p);
   assert(bp_uart_baud_solve(BP_UART_CLOCK_HZ,baud,&oracle)==BP_UART_BAUD_OK);
   assert(accepted==(bp_uart_baud_check(&oracle,&nominal,&worst)==BP_UART_BAUD_OK));
   if(accepted)assert(p.brg==oracle.brg && p.brgh==oracle.brgh && p.divisor==oracle.divisor);
 }
 puts("PASS 999938 baud requests use core solve/check and both plan fields; inaccurate fast requests rejected without substitution");
}
'''


def source(path, revision):
    if revision:
        return subprocess.check_output(["git", "show", revision + ":Firmware/" + path],
                                       cwd=ROOT, text=True, encoding="utf-8")
    return (ROOT / "Firmware" / path).read_text(encoding="utf-8")


def source_binary_io(revision):
    for path in ("protocol_binary/binary_io.c", "binary_io.c"):
        try:
            return source(path, revision)
        except (FileNotFoundError, subprocess.CalledProcessError):
            continue
    raise RuntimeError("binary_io.c not found in the working tree or revision")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--revision")
    parser.add_argument("--case", choices=("setup", "binary", "bridge", "common", "restore", "detection", "baud", "all"), default="all")
    args = parser.parse_args()
    uart = source("protocol_uart/uart.c", args.revision)
    core = source("core_system/proc_menu.c", args.revision)
    settings = re.search(r"typedef struct \{.*?static UARTSettings uart_settings[^;]*;", uart, re.S).group()
    table = re.search(r"const uint16_t UART_BRG_SPEED\[\] = \{.*?\};", uart, re.S).group()
    common = re.search(r"static const uint32_t UART_COMMON_BAUD_RATES\[\] = \{.*?\};", uart, re.S).group()
    plan_helpers = (re.search(r"static const uint32_t UART_PRESET_BAUD\[\] = \{.*?\};", uart, re.S).group() +
                    function(uart, "uart_plan_baud"))
    macros = "\n".join("#define " + x + " ((void)0)" for x in set(re.findall(r"\bMSG_\w+", uart)))
    for board in ("V4", "V3"):
        directory = ROOT / "Firmware/build/uart-test" / board
        directory.mkdir(parents=True, exist_ok=True)
        board_macro = "#define BUSPIRATE" + board + "\n"
        for case in ("setup", "binary", "bridge", "common", "restore", "detection", "baud"):
            if args.case not in ("all", case):
                continue
            restore = "\n".join(function(uart, n) for n in ("uart_cleanup", "uart_get_closest_common_rate", "uart_setup_execute", "uart_run_macro")).replace("inline ", "")
            setup_parser = function(core,"consumewhitechars") + function(core,"getint")
            if "int getint_with_spaces(" in core:
                setup_parser += function(core,"getint_with_spaces")
            bodies = {"setup": setup_parser + function(uart, "uart_setup_prepare"),
                       "binary": "", "bridge": restore,
                       "common": function(uart, "uart_get_closest_common_rate"), "restore": restore,
                       "baud": ""}
            if case == "detection":
                bodies[case] = "\n".join(function(uart, n) for n in
                                          ("uart_get_closest_common_rate", "uart_rx_level", "uart_wait_rx_level",
                                           "uart_sample_ticks", "uart_get_baud_rate"))
                if "static uint32_t uart_baud_sample_ticks(" in uart:
                    bodies[case] = "#define HAVE_SAMPLE_CLUSTER\n" + function(uart,"uart_baud_sample_ticks") + bodies[case]
            body = bodies[case]
            test = {"setup": SETUP_TEST, "binary": BINARY_TEST, "bridge": BRIDGE_TEST,
                     "common": COMMON_TEST, "restore": RESTORE_TEST, "detection": DETECTION_TEST, "baud": BAUD_TEST}[case]
            if case == "binary":
                dispatch = source_binary_io(args.revision)
                snippet = re.search(r"case BITBANG_COMMAND_UART:(.*?)break;", dispatch, re.S)[1] + "break;"
                assert "binUART" not in uart and "binUART" not in dispatch and "getlong(" not in uart and "raw_brg" not in uart
                test = test.replace("@UART_CASE@", snippet)
            definitions = "\n".join(re.findall(r"^#define UART_.*", uart, re.M))
            c = directory / (case + ".c")
            exe = c.with_suffix(".exe")
            prefix = PREFIX
            if case == "setup":
                prefix = re.sub(r"static void consumewhitechars\(void\)[^\n]*\n", "", prefix)
            if case == "detection":
                prefix = re.sub(r"static uint32_t uart_get_baud_rate[^\n]+\n", "", prefix)
            detection = DETECTION_PREFIX if case == "detection" else ""
            baud_helper = plan_helpers
            c.write_text("\n".join((board_macro, prefix, settings, table, common, macros, definitions,
                                     baud_helper, detection, body, test)), encoding="ascii")
            subprocess.run(["gcc", "-std=gnu99", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
                            "-Wno-unused-variable", "-Wno-unused-but-set-variable", "-Wno-implicit-fallthrough",
                            str(c), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True, timeout=10)
            print(board, case, "PASS", flush=True)


if __name__ == "__main__":
    main()
