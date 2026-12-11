# SPDX-License-Identifier: Apache-2.0
"""JSON evidence log for a migration run."""
from __future__ import annotations

from dataclasses import dataclass, field
import datetime as _dt
import json
from pathlib import Path
from typing import Any


def _now() -> str:
    return _dt.datetime.now(_dt.timezone.utc).isoformat()


@dataclass
class MigrationLog:
    tool: str = "bp-bootloader-migrate"
    records: list[dict[str, Any]] = field(default_factory=list)
    started: str = field(default_factory=_now)
    result: str = "running"

    def add(self, event: str, **detail: Any) -> None:
        self.records.append({"utc": _now(), "event": event, **detail})

    def set_result(self, result: str) -> None:
        self.result = result

    def as_dict(self) -> dict[str, Any]:
        return {
            "schema": 1,
            "tool": self.tool,
            "started": self.started,
            "finished": _now(),
            "result": self.result,
            "records": self.records,
        }

    def write(self, path: Path) -> None:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps(self.as_dict(), indent=2) + "\n",
                        encoding="utf-8")


def bytes_summary(data: bytes) -> dict[str, Any]:
    import hashlib
    return {"length": len(data), "sha256": hashlib.sha256(data).hexdigest()}
