# SPDX-License-Identifier: Apache-2.0
"""V3 orchestration: ds30 upload, updater GO handshake and P24QP readback."""
from __future__ import annotations

import time

from .errors import ProtocolError, VerificationError
from .p24qp import P24qpSession, V3Verification
from .plan import MigrationPlan
from .transport import Transport

GO_FRAME = bytes((0xA5, 0x5A, 0x42, 0x50, 0x01, 0xEC))
BANNER = "BP3-MIGRATE"


def read_line(transport: Transport, timeout: float) -> str | None:
    deadline = time.monotonic() + timeout
    data = bytearray()
    while time.monotonic() < deadline:
        chunk = transport.read(1, max(0.0, deadline - time.monotonic()))
        if not chunk:
            continue
        value = chunk[0]
        if value == 0x0A:
            return data.decode("latin1", errors="replace").strip("\r")
        if value in (0x0D,):
            continue
        if 0x20 <= value < 0x7F or value in (0x09,):
            data.append(value)
        if len(data) > 512:
            data.clear()
    return None


def wait_for_banner(transport: Transport, expected_crc: int,
                    timeout: float = 8.0) -> str:
    deadline = time.monotonic() + timeout
    seen: list[str] = []
    while time.monotonic() < deadline:
        line = read_line(transport, max(0.1, deadline - time.monotonic()))
        if line is None:
            continue
        seen.append(line)
        if "FAIL" in line:
            raise VerificationError(f"updater refused to run: {line}")
        if line.startswith(f"{BANNER} 1 image="):
            fields = line.split("image=", 1)[1].strip().split()
            if not fields:
                raise VerificationError("updater banner is missing its image CRC; GO not sent")
            value = fields[0]
            try:
                actual = int(value, 16)
            except ValueError as exc:
                raise VerificationError(
                    f"cannot parse updater image CRC from {line!r}") from exc
            if actual != expected_crc:
                raise VerificationError(
                    f"updater image CRC 0x{actual:08x} does not match the "
                    f"build manifest 0x{expected_crc:08x}; GO not sent")
            return line
    detail = " | ".join(seen[-6:]) if seen else "no serial output"
    raise VerificationError(
        "no V3 updater banner after the legacy loader timeout; if a PGC/PGD "
        f"jumper is fitted remove it and retry ({detail})")


def send_go_and_wait(transport: Transport, timeout: float = 20.0) -> list[str]:
    deadline = time.monotonic() + timeout
    lines: list[str] = []
    go_seen = False
    while time.monotonic() < deadline:
        if not go_seen:
            transport.write(GO_FRAME)
        line = read_line(transport, 0.4)
        if line is None:
            continue
        lines.append(line)
        if "FAIL" in line:
            raise VerificationError(f"updater failed: {line}")
        if line.startswith(f"{BANNER} GO"):
            go_seen = True
        if line.startswith(f"{BANNER} PASS"):
            return lines
        if go_seen and line.startswith(f"{BANNER} reset OK"):
            # PASS normally follows immediately; keep reading for it.
            continue
    if not go_seen:
        raise VerificationError(
            "updater did not accept the GO frame; no loader page was written")
    detail = " | ".join(lines[-8:])
    raise VerificationError(f"updater did not reach PASS ({detail})")


def wait_and_verify(transport: Transport, plan: MigrationPlan,
                    timeout: float = 5.0, attempts: int = 6) -> V3Verification:
    time.sleep(0.5)          # let the update app finish its reset
    transport.reset_input()
    session = P24qpSession(transport, timeout)
    last_error: Exception | None = None
    for _ in range(attempts):
        try:
            config = plan.manifest.image.config
            result = session.verify_loader(
                expected=plan.expected_loader,
                region_start=0xA800,
                words=plan.manifest.image.region_words,
                version=plan.manifest.image.version,
                config=config,
                application_entry=0xA7FC,
            )
            if not result.passed:
                raise VerificationError(
                    f"P24QP readback mismatch: {result.summary()}")
            return result
        except (ProtocolError, VerificationError) as exc:
            last_error = exc
            time.sleep(0.5)
    raise VerificationError(
        f"the new P24QP loader did not verify after reset: {last_error}")


def enter_legacy_bootloader(transport: Transport, timeout: float = 4.0) -> None:
    """Send the running firmware's '$' request and reset into ds30."""
    transport.reset_input()
    transport.write(b"\r")
    time.sleep(0.2)
    prompt = transport.read(256, 0.2)
    if b"HiZ>" not in prompt:
        # Return to the top-level HiZ prompt; '$' is only handled there.
        transport.write(b"#\r")
        time.sleep(0.3)
        transport.read(256, 0.2)
        transport.write(b"\r")
        time.sleep(0.2)
        transport.read(256, 0.2)
    transport.write(b"$\r")
    deadline = time.monotonic() + timeout
    confirmation = bytearray()
    while time.monotonic() < deadline:
        chunk = transport.read(1, 0.2)
        if not chunk:
            continue
        confirmation += chunk
        if b"Are you sure" in confirmation:
            transport.write(b"y")
            time.sleep(1.0)
            transport.reset_input()
            return
        if len(confirmation) > 8192:
            confirmation.clear()
    raise VerificationError(
        "the running V3 firmware did not show the '$' confirmation; "
        "enter the ds30 bootloader manually (no PGC/PGD jumper) and retry")
