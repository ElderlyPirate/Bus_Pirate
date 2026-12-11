# SPDX-License-Identifier: GPL-3.0-or-later
"""Execute updater C functions with NVM stand-ins, not a PIC timing model.

Generated C fixtures containing V3 functions remain GPL-3.0-or-later. They are
kept separate from the Apache-only host implementation and are never imported
or linked into it.
"""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

UPDATERS = Path(__file__).resolve().parents[2]


def function(source: str, name: str) -> str:
    match = re.search(r"(?:static\s+)?(?:int|void|bool)\s+" + name + r"\s*\([^)]*\)\s*\{", source)
    if not match:
        raise AssertionError(f"production function missing: {name}")
    depth = 1
    end = match.end()
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[match.start():end] + "\n"


def definitions(source: str, prefix: str) -> str:
    return "\n".join(re.findall(r"(?m)^#define " + prefix + r"[^\n]+", source)) + "\n"


class UpdaterFirmwareTests(unittest.TestCase):
    def run_c(self, code: str):
        cc = shutil.which(os.environ.get("HOST_CC", "gcc"))
        self.assertIsNotNone(cc, "install a native C compiler or set HOST_CC")
        build = UPDATERS / "v3/build/native-tests"
        build.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=build) as temp:
            path = Path(temp)
            source = path / "test.c"
            source.write_text("/* SPDX-License-Identifier: GPL-3.0-or-later */\n"
                              "#include <assert.h>\n#include <stdint.h>\n"
                              "#include <stdbool.h>\n#include <stdlib.h>\n"
                              + code, encoding="ascii")
            exe = path / ("test.exe" if os.name == "nt" else "test")
            result = subprocess.run([cc, "-std=c99", "-Wall", "-Wextra", "-Werror",
                                     str(source), "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            subprocess.run([str(exe)], check=True, timeout=10)

    def test_reset_goto_includes_zero_continuation(self):
        for target in ("v3", "v4"):
            source = (UPDATERS / target / "main.c").read_text()
            code = definitions(source, "RESET_") + r"""
static uint16_t written_low[64], written_upper[64];
static unsigned erases;
int nvm_erase_page(uint32_t address) { assert(address==0); ++erases; return 1; }
int nvm_program_row(uint32_t address, const uint16_t low[64], const uint16_t upper[64]) {
    unsigned i; assert(address==0);
    for(i=0;i<64;i++) { written_low[i]=low[i]; written_upper[i]=upper[i]; }
    return 1;
}
int nvm_verify_row(uint32_t a, const uint16_t low[64], const uint16_t upper[64]) {
    (void)a; (void)low; (void)upper; return 1;
}
void uart_puts(const char *text) { (void)text; }
void fatal(uint32_t error, bool touched) { (void)error; (void)touched; abort(); }
void error_loop(void) { abort(); }
int nvm_read_word(uint32_t a, uint16_t *low, uint8_t *upper) {
    *low=written_low[a/2]; *upper=(uint8_t)written_upper[a/2]; return 1;
}
"""
            if target == "v3":
                code += function(source, "make_blank_row")
            code += function(source, "write_reset_vector")
            if target == "v4":
                code += function(source, "check_reset_vector")
            code += r"""
int main(void) {
    unsigned i;
    write_reset_vector();
    assert(written_low[0]==RESET_GOTO_LOW && written_upper[0]==4);
    assert(written_low[1]==0 && written_upper[1]==0);
    for(i=2;i<64;i++) assert(written_low[i]==0xFFFF && written_upper[i]==0xFF);
"""
            if target == "v4":
                code += r"""
    erases=0; check_reset_vector(); assert(erases==0);
    written_low[1]=0xFFFF; check_reset_vector(); assert(erases==1);
    written_upper[1]=1; check_reset_vector(); assert(erases==2);
    written_upper[0]=0x84; check_reset_vector(); assert(erases==3);
"""
            code += "return 0; }\n"
            with self.subTest(target=target):
                self.run_c(code)

    def test_write_protection_precedes_every_latch_and_commit(self):
        for target in ("v3", "v4"):
            source = (UPDATERS / target / "flash.c").read_text()
            code = definitions(source, "NVMCON_") + r"""
uint16_t TBLPAG;
static unsigned latches, commits;
void __builtin_tblwtl(uint16_t a, uint16_t v) { (void)a; (void)v; ++latches; }
void __builtin_tblwth(uint16_t a, uint16_t v) { (void)a; (void)v; ++latches; }
int commit(uint16_t op) { assert(op==0x4042 || op==0x4001); ++commits; return 1; }
int nvm_commit(uint16_t op) { return commit(op); }
"""
            code += function(source, "nvm_erase_page") + function(source, "nvm_program_row")
            good_erase = [0, 0xA400, 0xA800] if target == "v3" else [0, 0x400, 0x1C00, 0x2000]
            good_rows = [0, 0xA800, 0xAB80] if target == "v3" else [0, 0x400, 0x1F80]
            code += "int main(void) { uint16_t low[64]={0}, upper[64]={0}; unsigned i;\n"
            samples = [1, 0x80, 0x200, 0x400, 0x2000, 0x2400, 0x4000, 0x6000,
                       0x8000, 0xA000, 0xA400, 0xA780, 0xA800, 0xAC00,
                       0x10000, 0x2A800, 0x2AC00, 0xFFFFFFFF]
            for operation, allowed in (("erase_page", good_erase), ("program_row", good_rows)):
                for address in sorted(set(samples + allowed)):
                    args = "" if operation == "erase_page" else ",low,upper"
                    expected = int(address in allowed)
                    code += f"latches=commits=0; assert(nvm_{operation}(0x{address:X}UL{args})=={expected});\n"
                    code += ("assert(commits==1 && latches>0);\n" if expected
                             else "assert(commits==0 && latches==0);\n")
            code += "for(i=0;i<64;i++) { upper[i]=0x100; }\nlatches=commits=0;\n"
            code += "assert(!nvm_program_row(0,low,upper)); assert(!latches && !commits); return 0; }\n"
            with self.subTest(target=target):
                self.run_c(code)

    def test_runtime_target_gate_restores_table_page(self):
        for target, identity in (("v3", 0x447), ("v4", 0x1019)):
            source = (UPDATERS / target / "main.c").read_text()
            code = r"""
uint16_t TBLPAG, device;
uint16_t __builtin_tblrdl(uint16_t a) { assert(TBLPAG==0xFF && a==0); return device; }
""" + function(source, "target_supported")
            code += f"int main(void) {{ TBLPAG=2; device=0x{identity:X}; assert(target_supported()); assert(TBLPAG==2);\n"
            code += "device=0xFFFF; assert(!target_supported()); assert(TBLPAG==2); return 0; }\n"
            with self.subTest(target=target):
                self.run_c(code)


if __name__ == "__main__":
    unittest.main(verbosity=2)
