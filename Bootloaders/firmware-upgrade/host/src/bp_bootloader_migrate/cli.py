# SPDX-License-Identifier: Apache-2.0
"""Command-line entry point for the legacy bootloader migration tool."""
from __future__ import annotations

import argparse
import json
import math
from pathlib import Path
import sys
import tempfile
import time

from . import __version__
from .board_state import (
    NEW_DFU, OLD_APP, OLD_LOADER, V4BoardState, detect_v4_state,
)
from .detection import detect_source
from .dfu import DfuUtil, verify_v4
from .ds30 import Ds30Session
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
    find_serial_ports, get_port_info, list_serial_ports,
)
from . import v3 as v3_flow
from . import v4 as v4_flow


def _positive_timeout(value: str) -> float:
    try:
        seconds = float(value)
    except ValueError as exc:
        raise argparse.ArgumentTypeError("timeout must be a positive finite number") from exc
    if not math.isfinite(seconds) or seconds <= 0:
        raise argparse.ArgumentTypeError("timeout must be a positive finite number")
    return seconds


def _parse_args(argv: list[str] | None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        prog="bp-bootloader-migrate",
        description=(
            "One-time ds30 -> new v5 migration of a Bus Pirate V3 or V4 board: "
            "P24QP (V3) or USB DFU (V4) through the old ds30 source loader."),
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
        command.add_argument("--timeout", type=_positive_timeout, default=5.0,
                             help="legacy protocol response timeout in seconds")

    for name in ("v3", "v4"):
        command = sub.add_parser(name, help=f"migrate a Bus Pirate {name.upper()} board")
        common(command)
        command.add_argument("--enter", action="store_true",
                             help="send the old application's '$' entry request "
                                  "first (old application only; not needed when "
                                  "the old loader is already resident)")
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
    if manifest.target != args.command:
        raise ManifestError(
            f"{args.command} command cannot use a {manifest.target} updater/manifest")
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


def _v4_state(args: argparse.Namespace) -> V4BoardState:
    dfu = DfuUtil(args.dfu_util)
    try:
        devices = dfu.list_devices() if dfu.available else []
    except MigrationError:
        devices = []
    try:
        ports = list_serial_ports()
    except TransportError:
        ports = []
    return detect_v4_state(ports, devices)


def _report_v4_state(state: V4BoardState, log: MigrationLog) -> None:
    log.add("v4_state", kind=state.kind, port=state.port,
            migration_ready=state.migration_ready,
            dfu_serial=state.dfu.serial if state.dfu else None,
            dfu_version=(f"0x{state.dfu.version:04x}" if state.dfu else None),
            message=state.message, notes=list(state.notes))


def _print_v4_state(state: V4BoardState) -> None:
    print(f"V4 board state: {state.kind}")
    print(state.message)
    for note in state.notes:
        print(f"  note: {note}")


def _gate(transport: RecordingTransport, target: str, plan: object,
          log: MigrationLog, timeout: float,
          port_info: object | None = None) -> object:
    result = detect_source(transport, target, plan, timeout, port_info)  # type: ignore[arg-type]
    log.add("detection", target=target, accepted=result.accepted,
            reason=result.reason, partition=result.partition,
            notes=list(result.notes),
            device_id=result.info.device_id if result.info else None,
            version=result.info.version if result.info else None,
            status=(f"0x{result.info.status:02x}" if result.info else None))
    if not result.accepted:
        raise VerificationError(f"source gate refused: {result.reason}")
    print(f"Source gate accepted: {result.summary()}")
    for note in result.notes:
        print(f"  note: {note}")
    return result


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
        _gate(transport, "v3", plan, log, args.timeout)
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
    state: V4BoardState | None = None
    if args.enter:
        app_port = args.app_port or find_serial_port(0x04D8, 0xFB00)
        if app_port:
            print(f"Entering the legacy loader through {app_port}...")
            port = v4_flow.enter_legacy_bootloader(app_port)
            log.add("entry", method="firmware-$", app_port=app_port,
                    loader_port=port)
        else:
            state = _v4_state(args)
            _report_v4_state(state, log)
            if port:
                print("No old-application CDC port; using the supplied --port "
                      "as the old ds30 loader.")
            elif state.kind == OLD_LOADER:
                print("Old ds30 loader is already resident; --enter is not "
                      "needed.")
                port = state.port
            elif state.kind == NEW_DFU:
                _print_v4_state(state)
                log.set_result("prerequisite-not-met")
                return 4
            elif state.kind == OLD_APP:
                raise MigrationError(state.message)
            else:
                raise MigrationError(state.message + "\n" + describe_ports())

    if not port:
        state = _v4_state(args)
        _report_v4_state(state, log)
        if state.kind == OLD_LOADER:
            port = state.port
            print(f"Using old ds30 loader port {port}")
        elif state.kind == NEW_DFU:
            # Valid board state, but the migration upload cannot run against
            # a DFU interface. The ICSP install of the old loader has not
            # happened yet; no COM6/application port is required for that.
            _print_v4_state(state)
            log.set_result("prerequisite-not-met")
            return 4
        elif state.kind == OLD_APP:
            _print_v4_state(state)
            log.set_result("prerequisite-not-met")
            return 4
        else:
            raise MigrationError(state.message + "\n" + describe_ports())

    existing_dfu = DfuUtil(args.dfu_util)
    if existing_dfu.available and existing_dfu.bpv4_loader() is not None:
        raise VerificationError(
            "a v5 DFU device is already present; disconnect other boards before "
            "migration so verification cannot succeed against the wrong device")
    transport = _open_transport(port)
    try:
        try:
            _gate(transport, "v4", plan, log, args.timeout,
                  get_port_info(port))
        except VerificationError as exc:
            dfu = DfuUtil(args.dfu_util)
            if dfu.available and dfu.bpv4_loader() is not None:
                raise VerificationError(
                    "the board already enumerates as the new v5 DFU loader; "
                    "nothing to migrate") from exc
            raise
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
        print("DFU ENUMERATION PASS: the new v5 DFU loader is running, but raw "
              "upload checks were skipped.")
        log.set_result("pass-enumeration-only")
    print("Actual loader-code byte equality requires ICSP; DFU masks that window.")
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
    ports = []
    try:
        ports = list_serial_ports()
        print(describe_ports())
    except TransportError as exc:
        print(f"  {exc}")
    dfu = DfuUtil(args.dfu_util)
    devices = []
    if dfu.available:
        try:
            devices = dfu.list_devices()
        except MigrationError as exc:
            print(f"DFU devices: dfu-util error: {exc}")
        else:
            print("DFU devices:")
            print("\n".join("  " + device.line for device in devices)
                  if devices else "  none")
    else:
        print("DFU devices: dfu-util not found")

    state = detect_v4_state(ports, devices)
    print(f"V4 board state: {state.kind} - {state.message}")
    for note in state.notes:
        print(f"  note: {note}")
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
