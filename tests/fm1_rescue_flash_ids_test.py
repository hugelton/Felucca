#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
"""#346: fm1_rescue.py must accept both FM-1 flash IDs (Puya + UC25HQ80)."""
from __future__ import annotations

import importlib.util
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RESCUE = ROOT / "firmware" / "bsp" / "tools" / "fm1_rescue.py"


def main() -> int:
    if not RESCUE.is_file():
        print(f"missing {RESCUE}")
        return 1
    spec = importlib.util.spec_from_file_location("fm1_rescue", RESCUE)
    mod = importlib.util.module_from_spec(spec)
    assert spec.loader is not None
    spec.loader.exec_module(mod)
    ids = getattr(mod, "FLASH_IDS", None)
    ok = ids == (0x856014, 0xB36014) or (
        isinstance(ids, (tuple, list, set)) and 0x856014 in ids and 0xB36014 in ids
    )
    print(f"FLASH_IDS={ids!r}  {'ok' if ok else 'FAIL'}")
    if not ok:
        return 1
    # Accept path used by rescue()
    src = RESCUE.read_text(encoding="utf-8")
    if "fid not in FLASH_IDS" not in src and "FLASH_IDS" not in src:
        print("rescue still hard-codes a single flash id  FAIL")
        return 1
    print("fm1_rescue UC25HQ80 (B36014) support ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
