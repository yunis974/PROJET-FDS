#!/usr/bin/env python3
"""Capture I2C via Logic 2 (automation API) en boucle et decode les trames PCA9685.

Usage: ~/.venvs/saleae/bin/python tools/i2c_live.py --scl 0 --sda 1 --dur 2 --loops 0
(loops 0 = infini)
"""
import argparse, csv, os, sys, tempfile
from saleae import automation

REGS = {0x00: "MODE1", 0x01: "MODE2", 0xFE: "PRESCALE", 0xFA: "ALL_LED_ON_L",
        0xFB: "ALL_LED_ON_H", 0xFC: "ALL_LED_OFF_L", 0xFD: "ALL_LED_OFF_H"}
SERVO_MIN, SERVO_MAX = 0x0CD, 0x19A


def reg_name(r):
    if r in REGS:
        return REGS[r]
    if 0x06 <= r <= 0x45:
        ch, off = divmod(r - 0x06, 4)
        return f"LED{ch}_{['ON_L', 'ON_H', 'OFF_L', 'OFF_H'][off]}"
    return f"REG_0x{r:02X}"


def parse_csv(path):
    """Regroupe les lignes de l'analyseur I2C en transactions (start..stop)."""
    txs, cur = [], None
    with open(path, newline="") as f:
        for row in csv.DictReader(f):
            typ = row.get("type", "")
            t = float(row.get("start_time", 0) or 0)
            if typ == "start":
                if cur and cur["bytes"]:
                    cur["restart"] = True  # repeated start: on garde dans la meme tx
                    cur["bytes"].append(("RS", None, None))
                else:
                    cur = {"t": t, "bytes": [], "restart": False}
            elif typ == "address" and cur is not None:
                addr = int(row["address"], 16) if row.get("address") else None
                read = row.get("read", "").lower() == "true"
                ack = row.get("ack", "").lower() == "true"
                cur["bytes"].append(("A", (addr, read), ack))
            elif typ == "data" and cur is not None:
                cur["bytes"].append(("D", int(row["data"], 16), row.get("ack", "").lower() == "true"))
            elif typ == "stop" and cur is not None:
                txs.append(cur)
                cur = None
    if cur:
        txs.append(cur)
    return txs


def describe(tx, state):
    parts, addr, data, nack = [], None, [], False
    for kind, v, ack in tx["bytes"]:
        if kind == "RS":
            parts.append("Sr")
        elif kind == "A":
            a, rd = v
            addr = a
            parts.append(f"[{a:#04x} {'R' if rd else 'W'}]{'' if ack else ' NACK!'}")
            nack |= not ack
        else:
            data.append(v)
            parts.append(f"{v:02X}{'' if ack else '~'}")
    raw = " ".join(parts)
    meaning = ""
    if addr == 0x40 and data:
        reg = data[0]
        if tx["restart"]:
            meaning = f"LECTURE {reg_name(reg)}" + (f" = {data[1]:#04x}" if len(data) > 1 else "")
        elif len(data) >= 2:
            val = data[1]
            meaning = f"{reg_name(reg)} <- {val:#04x}"
            if reg == 0x00:
                meaning += " (SLEEP)" if val & 0x10 else " (WAKE)"
            if reg == 0xFE:
                meaning += f" (~{25e6 / (4096 * (val + 1)):.1f} Hz)"
            if 0x06 <= reg <= 0x45:
                ch, off = divmod(reg - 0x06, 4)
                state.setdefault(ch, [0, 0, 0, 0])[off] = val
                if off == 3:
                    on = state[ch][0] | (state[ch][1] << 8)
                    offc = state[ch][2] | (state[ch][3] << 8)
                    us = (offc - on) * 20000 / 4096
                    ang = (offc - SERVO_MIN) * 180 / (SERVO_MAX - SERVO_MIN)
                    meaning += f"  ==> CH{ch}: ON={on} OFF={offc} ({us:.0f} us, ~{ang:.0f} deg)"
    elif addr is not None and addr != 0x40:
        meaning = "adresse inattendue"
    return f"{tx['t']:10.6f}s  {raw:<28} {meaning}", nack


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--scl", type=int, default=1)
    ap.add_argument("--sda", type=int, default=0)
    ap.add_argument("--dur", type=float, default=2.0)
    ap.add_argument("--rate", type=int, default=0, help="digital sample rate (0 = auto)")
    ap.add_argument("--loops", type=int, default=1)
    ap.add_argument("--port", type=int, default=10430)
    ap.add_argument("--save", default="")
    ap.add_argument("--compact", action="store_true", help="1 ligne par commande servo")
    a = ap.parse_args()

    with automation.Manager.connect(port=a.port) as m:
        devs = m.get_devices()
        if not devs:
            sys.exit("Aucun analyseur detecte par Logic 2")
        dev = devs[0]
        print(f"Device: {dev.device_type} {dev.device_id}")
        rates = [a.rate] if a.rate else [12_500_000, 10_000_000, 8_000_000, 6_250_000, 4_000_000, 2_000_000, 1_000_000, 500_000]
        n = 0
        while a.loops == 0 or n < a.loops:
            n += 1
            cap = None
            for r in rates:
                cfg = automation.LogicDeviceConfiguration(enabled_digital_channels=[a.scl, a.sda],
                                                          digital_sample_rate=r)
                try:
                    cap = m.start_capture(device_id=dev.device_id, device_configuration=cfg,
                                          capture_configuration=automation.CaptureConfiguration(
                                              capture_mode=automation.TimedCaptureMode(duration_seconds=a.dur)))
                    rates = [r]
                    break
                except Exception as e:
                    last = e
            if cap is None:
                sys.exit(f"start_capture a echoue: {last}")
            with cap:
                cap.wait()
                an = cap.add_analyzer("I2C", label="i2c", settings={"SCL": a.scl, "SDA": a.sda})
                with tempfile.TemporaryDirectory() as d:
                    path = os.path.join(d, "i2c.csv")
                    cap.export_data_table(filepath=path, analyzers=[
                        automation.DataTableExportConfiguration(analyzer=an, radix=automation.RadixType.HEXADECIMAL)])
                    txs = parse_csv(path)
                    if a.save:
                        import shutil; shutil.copy(path, a.save)
                print(f"\n=== capture {n} ({a.dur}s @ {rates[0]/1e6:g} MS/s) : {len(txs)} transactions ===")
                state, nacks = {}, 0
                for tx in txs:
                    line, nk = describe(tx, state)
                    nacks += nk
                    if not a.compact or "==>" in line or "NACK" in line or "LECTURE" in line or "MODE1" in line or "PRESCALE" in line:
                        print(line)
                if nacks:
                    print(f"!! {nacks} transaction(s) avec NACK")
                if not txs:
                    print("(rien sur le bus — verifie cablage/canaux SCL/SDA, ou l'angle n'a pas bouge de >2 deg)")


if __name__ == "__main__":
    main()
