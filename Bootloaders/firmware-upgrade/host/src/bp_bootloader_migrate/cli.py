# SPDX-License-Identifier: Apache-2.0
"""Command-line entry point for the legacy bootloader migration tool."""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import sys
import tempfile
import time

from . import __version__
from .dfu import DfuUtil, verify_v4
from .ds30 import Ds30Session, V3_DEVICE_IDS, V4_DEVICE_IDS
from .errors import (
    ImageError, ManifestError, MigrationError, ProtocolError, TransportError,
    VerificationError,
)
from .hexfile import read_hex
from .log import MigrationLog
from .manifest import load_manifest
from .p24qp import P24qpSession
from .plan import build_plan, describe_plan
from .transport import (
    RecordingTransport, SerialTransport, describe_ports, find_serial_port,
    find_serial_ports, list_serial_ports,
)
from . import v3 as v3_flow
from . import v4 as v4_flow


def _parse_args(argv: list[str] | None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        prog="bp-bootloader-migrate",
        description=(
            "One-time migration of a Bus Pirate V3 ds30/5.0 or V4 CDC/ds30/5.0 "
            "board to the P24QP or USB DFU loader through the old loader."),
    )
    parser.add_argument("--version", action="version", version=__version__)
    sub = parser.add_subparsers(dest="command", required=True)

    def common(command: argparse.ArgumentParser) -> None:
        command.add_argument("--updater", type=Path, required=True,
                             help="updater HEX produced by updaters/<target>/")
        command.add_argument("--manifest", type=Path, required=True,
                             help="matching build manifest.json")
        command.add_argument("--port", help="serial port of the legacy bootloader")
        command.add_argument("--yes", action="store_true",
                             help="confirm the destructive loader replacement")
        command.add_argument("--dry-run", action="store_true",
                             help="validate images and print the write plan only")
        command.add_argument("--log", type=Path,
                             help="write a JSON evidence log here")
        command.add_argument("--timeout", type=float, default=5.0,
                             help="legacy protocol response timeout in seconds")

    for name in ("v3", "v4"):
        command = sub.add_parser(name, help=f"migrate a Bus Pirate {name.upper()} board")
        common(command)
        command.add_argument("--enter", action="store_true",
                             help="send the firmware's '$' entry request first")
        if name == "v4":
            command.add_argument("--app-port",
                                 help="application CDC port for --enter")
            command.add_argument("--dfu-util",
                                 help="path to dfu-util (default: PATH)")
            command.add_argument("--no-dfu-verify", action="store_true",
                                 help="do not wait for the DFU device")
            command.add_argument("--no-dfu-readback", action="store_true",
                                 help="skip the read-only raw DFU upload check")

    detect = sub.add_parser("detect", help="identify a connected board or loader")
    detect.add_argument("--port", help="serial port to probe")
    detect.add_argument("--dfu-util", help="path to dfu-util")
    return parser.parse_args(argv)


def _load(args: argparse.Namespace) -> tuple[object, object, object]:
    updater = read_hex(args.updater)
    manifest = load_manifest(args.manifest)
    plan = build_plan(updater, manifest)  # type: ignore[arg-type]
    return updater, manifest, plan


def _print_header(plan: object, log: MigrationLog) -> None:
    print(describe_plan(plan))  # type: ignore[arg-type]
    log.add("plan", target=plan.target,  # type: ignore[attr-defined]
            pages=len(plan.pages), rows=plan.row_count,  # type: ignore[attr-defined]
            entry_target=f"0x{plan.entry_target:06x}",  # type: ignore[attr-defined]
            updater_sha256=plan.manifest.updater_hex_sha256,  # type: ignore[attr-defined]
            loader_sha256=plan.manifest.image.loader_hex_sha256,  # type: ignore[attr-defined]
            image_crc32=f"0x{plan.manifest.image.image_crc32:08x}")  # type: ignore[attr-defined]


def _write_progress(log: MigrationLog):
    state = {"address": None}

    def progress(action: str, address: int) -> None:
        log.add(f"ds30_{action}", address=f"0x{address:06x}")
        if action == "erase":
            print(f"  erase {address:#06x} ", end="", flush=True)
            state["address"] = address
        else:
            print(".", end="", flush=True)
    return progress


def _require_yes(args: argparse.Namespace) -> None:
    if not args.yes:
        raise MigrationError(
            "refusing to replace the bootloader without --yes; "
            "run --dry-run first and read the plan")


def _open_transport(port: str) -> RecordingTransport:
    return RecordingTransport(SerialTransport(port))


def _hello_v3(transport: RecordingTransport, log: MigrationLog,
              timeout: float) -> None:
    session = Ds30Session(transport, timeout)
    try:
        info = session.hello()
    except ProtocolError as exc:
        try:
            version = P24qpSession(transport, 2.0).rd_ver()
            if version == b"\x00\x02\x00\x05":
                raise VerificationError(
                    "the board already answers as a P24QP loader; "
                    "it has already been migrated") from exc
        except VerificationError:
            raise
        except Exception:
            pass
        raise VerificationError(
            "no legacy ds30 hello response. Use the firmware's '$' command "
            "(no PGC/PGD jumper) or check the port and baud rate") from exc
    log.add("ds30_hello", device_id=info.device_id, version=info.version,
            status=f"0x{info.status:02x}", board=info.board)
    if info.board != "v3":
        raise VerificationError(
            f"this is a {info.board} board (device ID {info.device_id}); "
            "use the v4 command")
    if info.device_id not in V3_DEVICE_IDS:
        raise VerificationError(f"unsupported V3 device ID {info.device_id}")
    if info.version_major not in (4, 5):
        raise VerificationError(
            f"unexpected legacy loader version {info.version}; "
            "this tool targets ds30 4.x/5.x")
    print(f"Legacy V3 ds30 loader {info.version} detected (device {info.device_id})")


def _hello_v4(transport: RecordingTransport, log: MigrationLog,
              timeout: float) -> None:
    session = Ds30Session(transport, timeout)
    try:
        info = session.hello()
    except ProtocolError as exc:
        raise VerificationError(
            "no legacy V4 CDC/ds30 hello response. Use the firmware's '$' "
            "command or the NORMAL button, and check the 04d8:faff port") from exc
    log.add("ds30_hello", device_id=info.device_id, version=info.version,
            status=f"0x{info.status:02x}", board=info.board)
    if info.board != "v4":
        raise VerificationError(
            f"this is a {info.board} board (device ID {info.device_id}); "
            "use the v3 command")
    if info.device_id not in V4_DEVICE_IDS:
        raise VerificationError(f"unsupported V4 device ID {info.device_id}")
    if info.version_major != 5:
        raise VerificationError(
            f"unexpected legacy loader version {info.version}; "
            "this tool targets the 5.0 CDC loader")
    print(f"Legacy V4 CDC/ds30 loader {info.version} detected (device {info.device_id})")


def _run_v3(args: argparse.Namespace, log: MigrationLog) -> int:
    _, _, plan = _load(args)
    _print_header(plan, log)
    if args.dry_run:
        log.set_result("dry-run")
        return 0
    _require_yes(args)
    if not args.port:
        raise MigrationError("--port is required for a V3 board")

    transport = _open_transport(args.port)
    try:
        if args.enter:
            print("Entering the legacy ds30 loader through the firmware '$' command...")
            v3_flow.enter_legacy_bootloader(transport)
            log.add("entry", method="firmware-$")
        _hello_v3(transport, log, args.timeout)
        print("Uploading the temporary updater through the legacy loader...")
        session = Ds30Session(transport, args.timeout)
        session.write_plan(plan, _write_progress(log))
        print("\nUpload complete; waiting for the updater banner...")
        log.add("upload_complete", rows=plan.row_count)
        banner = v3_flow.wait_for_banner(
            transport, plan.manifest.image.image_crc32)
        log.add("updater_banner", line=banner)
        print(f"Updater running: {banner}")
        go_lines = v3_flow.send_go_and_wait(transport)
        for line in go_lines:
            log.add("updater", line=line)
        print("Updater reached PASS; verifying the new P24QP loader by readback...")
        result = v3_flow.wait_and_verify(transport, plan, timeout=args.timeout)
        log.add("p24qp_verification", passed=result.passed,
                summary=result.summary())
        print(f"PASS: {result.summary()}")
        log.set_result("pass")
        return 0
    finally:
        transport.close()


def _run_v4(args: argparse.Namespace, log: MigrationLog) -> int:
    _, _, plan = _load(args)
    _print_header(plan, log)
    if args.dry_run:
        log.set_result("dry-run")
        return 0
    _require_yes(args)

    port = args.port
    if args.enter:
        app_port = args.app_port or find_serial_port(0x04D8, 0xFB00)
        if not app_port:
            raise MigrationError(
                "no unique V4 application CDC port (04d8:fb00); "
                "pass --app-port\n" + describe_ports())
        print(f"Entering the legacy loader through {app_port}...")
        port = v4_flow.enter_legacy_bootloader(app_port)
        log.add("entry", method="firmware-$", app_port=app_port, loader_port=port)
    if not port:
        ports = find_serial_ports(0x04D8, 0xFAFF)
        if len(ports) == 1:
            port = ports[0]
        elif len(ports) > 1:
            raise MigrationError(
                "multiple V4 legacy loader ports are present; pass --port\n"
                + describe_ports())
        else:
            raise MigrationError(
                "no V4 legacy CDC loader port (04d8:faff); pass --port or use "
                "--enter\n" + describe_ports())

    transport = _open_transport(port)
    try:
        _hello_v4(transport, log, args.timeout)
        print("Uploading the temporary updater through the legacy loader...")
        session = Ds30Session(transport, args.timeout)
        session.write_plan(plan, _write_progress(log))
        print("\nUpload complete; asking the legacy loader to restart...")
        ack = session.restart(expect_ack=True)
        log.add("restart", acknowledged=ack)
        if not ack:
            print("No restart ACK; continuing to poll for the DFU device.")
    finally:
        transport.close()

    dfu = DfuUtil(args.dfu_util)
    if args.no_dfu_verify:
        print("UPLOAD COMPLETE. DFU verification was skipped by request.")
        log.set_result("upload-complete-verification-not-run")
        return 3
    if not dfu.available:
        print("UPLOAD COMPLETE. dfu-util was not found, so the DFU device was "
              "not verified. Install dfu-util 0.11 and run 'dfu-util -l'.")
        log.set_result("upload-complete-verification-not-run")
        return 3

    print("Waiting for the new DFU loader to enumerate...")
    try:
        device = v4_flow.wait_for_dfu(dfu, timeout=30.0)
    except VerificationError as exc:
        if v4_flow.wait_for_legacy_return(2.0):
            raise VerificationError(
                "the updater aborted and the legacy CDC loader is back; "
                "the board is recoverable. The loader is resident, so retry "
                "without --enter.") from exc
        raise
    log.add("dfu_device", vid=f"{device.vid:04x}", pid=f"{device.pid:04x}",
            version=f"0x{device.version:04x}", serial=device.serial)

    readback_path: Path | None = None
    if not args.no_dfu_readback:
        if args.log:
            readback_path = args.log.with_name(args.log.stem + "-dfu-readback.bin")
        else:
            readback_path = Path(tempfile.gettempdir()) / "bp4-dfu-readback.bin"
    verification = verify_v4(device, dfu, readback_path)
    log.add("dfu_verification", passed=verification.passed,
            summary=verification.summary(),
            readback_path=str(readback_path) if readback_path else None)
    if not verification.passed:
        raise VerificationError(
            f"DFU verification failed: {verification.summary()}")
    if verification.readback_checked:
        print("PASS: DFU loader enumerated and raw readback confirms the loader "
              "window is masked and the application entry is blank.")
        print(f"DFU readback evidence: {readback_path}")
        log.set_result("pass")
    else:
        print("DFU ENUMERATION PASS: the 5.0 DFU loader is running, but raw "
              "readback was skipped, so loader integrity is not independently "
              "confirmed.")
        log.set_result("pass-enumeration-only")
    print("Install a fresh application with Bootloaders/host/dfu_image.py and "
          "dfu-util; the legacy application was replaced by the updater.")
    return 0


def _run_detect(args: argparse.Namespace) -> int:
    print(f"bp-bootloader-migrate {__version__}")
    if args.port:
        transport = _open_transport(args.port)
        try:
            try:
                info = Ds30Session(transport, 2.0, hello_timeout=2.0).hello()
                print(f"legacy ds30: device={info.device_id} version={info.version} "
                      f"board={info.board} status=0x{info.status:02x}")
            except MigrationError as ds30_error:
                try:
                    version = P24qpSession(transport, 2.0).rd_ver()
                    print(f"P24QP loader: RD_VER={version.hex()}")
                except MigrationError:
                    print(f"no legacy ds30 or P24QP response: {ds30_error}")
        finally:
            transport.close()
    print("serial ports:")
    try:
        print(describe_ports())
    except TransportError as exc:
        print(f"  {exc}")
    dfu = DfuUtil(args.dfu_util)
    if dfu.available:
        devices = dfu.list_devices()
        print("DFU devices:")
        print("\n".join("  " + device.line for device in devices) if devices
              else "  none")
    else:
        print("DFU devices: dfu-util not found")
    return 0


def main(argv: list[str] | None = None) -> int:
    args = _parse_args(argv)
    log = MigrationLog()
    log.add("start", version=__version__, command=args.command,
            updater=str(getattr(args, "updater", None)),
            manifest=str(getattr(args, "manifest", None)))
    try:
        if args.command == "v3":
            result = _run_v3(args, log)
        elif args.command == "v4":
            result = _run_v4(args, log)
        elif args.command == "detect":
            result = _run_detect(args)
            log.set_result("detect")
        else:  # pragma: no cover - argparse prevents this
            raise MigrationError(f"unknown command {args.command}")
    except (MigrationError, OSError) as exc:
        log.add("error", message=str(exc))
        log.set_result("fail")
        print(f"ERROR: {exc}", file=sys.stderr)
        result = 1
    except KeyboardInterrupt:
        log.add("error", message="interrupted")
        log.set_result("interrupted")
        print("Interrupted.", file=sys.stderr)
        result = 130
    finally:
        if getattr(args, "log", None):
            log.write(args.log)
            print(f"Log: {args.log}")
    return result


if __name__ == "__main__":  # pragma: no cover
    raise SystemExit(main())
