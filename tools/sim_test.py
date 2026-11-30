"""Run the firmware in Renode through renode/scenario.resc and check the UART output.

    python3 tools/sim_test.py [--renode /path/to/renode]
Needs: firmware built with `make SIM=1` (firmware/build-sim/sensor_node.elf) and Renode 1.15+.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def find_renode(arg: str | None) -> str:
    for cand in (arg, shutil.which("renode"), os.path.expanduser("~/tools/renode_1.17.1-portable/renode")):
        if cand and Path(cand).exists():
            return cand
    sys.exit("renode not found: pass --renode")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--renode")
    a = ap.parse_args()
    elf = ROOT / "firmware" / "build-sim" / "sensor_node.elf"
    if not elf.exists():
        sys.exit("build first: make -C firmware SIM=1")
    cmd = [find_renode(a.renode), "--disable-gui", "--console", "-e",
           f"$bin=@{elf}; include @{ROOT / 'renode' / 'scenario.resc'}"]
    out = subprocess.run(cmd, capture_output=True, text=True, timeout=600, cwd=ROOT).stdout
    uart = [re.sub(r"^.*?\] ", "", ln.split("usart2: ", 1)[1]).strip() for ln in out.splitlines() if "usart2: [" in ln]
    uart = [u for u in uart if u]
    (ROOT / "docs").mkdir(exist_ok=True)
    (ROOT / "docs" / "sim_uart_log.txt").write_text("\n".join(uart) + "\n", encoding="utf-8")

    samples = [ln for ln in uart if ln.startswith("#")]
    alarms = [re.search(r"alarm=(\w+)", ln).group(1) for ln in samples]
    checks = {
        "boot banner printed": any(ln.startswith("Sensor node v") for ln in uart),
        "periodic samples (one per second, >= 30)": len(samples) >= 30,
        "1 s period without drift": all(abs(float(re.search(r"t=([\d.]+)s", s).group(1)) - (i + 1)) < 0.05
                                        for i, s in enumerate(samples[:10])),
        "starts NORMAL at 24.5 C": alarms[:3] == ["NORMAL"] * 3,
        "HIGH alarm after heating to 35 C": "HIGH" in alarms,
        "CLI 'set high 40' accepted": "ok" in uart,
        "LOW alarm after cooling to 5 C": "LOW" in alarms,
        "alarm sequence NORMAL -> HIGH -> NORMAL -> LOW": "".join(x[0] for x in alarms).replace("NN", "N").find("NHN") >= 0
                                                         and alarms[-1] == "LOW",
        "status shows new threshold": any("high=40.00C" in ln for ln in uart),
        "stats reports zero I2C errors": any("i2c_errors=0" in ln for ln in uart),
        "no fatal error / stack overflow": not any("FATAL" in ln for ln in uart),
    }
    # collapse repeats for the sequence check
    seq = [x for i, x in enumerate(alarms) if i == 0 or alarms[i - 1] != x]
    checks["alarm sequence NORMAL -> HIGH -> NORMAL -> LOW"] = seq[:4] == ["NORMAL", "HIGH", "NORMAL", "LOW"]
    for name, ok in checks.items():
        print(f"{'PASS' if ok else 'FAIL'}  {name}")
    print(f"\nalarm transitions: {' -> '.join(seq)}; {len(samples)} samples; log: docs/sim_uart_log.txt")
    return 0 if all(checks.values()) else 1


if __name__ == "__main__":
    sys.exit(main())
