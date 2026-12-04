#!/usr/bin/env python3
"""Build the single-file web test station: station.html + esptool-js + the self-test firmware images.

Run after `pio run` (from firmware/ptl-rail-selftest):  python3 web/build_web.py [path/to/PTL-RAIL.kicad_pcb]
The board drawing is generated from the KiCad PCB (default ../../PTL-RAIL/PTL-RAIL.kicad_pcb), so it follows layout changes.
Output: web/dist/ptl-rail-test-station.html  (open it in Chrome/Edge, no server needed)
"""
import base64, datetime, glob, json, os, re, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pcb_svg

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
BUILD = os.path.join(ROOT, ".pio", "build", "ptl-rail")
PCB_FILE = os.path.normpath(os.path.join(ROOT, "..", "..", "PTL-RAIL", "PTL-RAIL.kicad_pcb"))


def find_boot_app0():
    cands = glob.glob(os.path.expanduser("~/.platformio/packages/framework-arduinoespressif32*/tools/partitions/boot_app0.bin"))
    if not cands:
        sys.exit("boot_app0.bin not found: build once with PlatformIO first")
    return cands[0]


def fw_version():
    m = re.search(r'#define FW_VERSION "([^"]+)"', open(os.path.join(ROOT, "src", "main.cpp")).read())
    return m.group(1) if m else "unknown"


def main():
    parts = [
        ("bootloader.bin", 0x0000, os.path.join(BUILD, "bootloader.bin")),
        ("partitions.bin", 0x8000, os.path.join(BUILD, "partitions.bin")),
        ("boot_app0.bin", 0xE000, find_boot_app0()),
        ("firmware.bin", 0x10000, os.path.join(BUILD, "firmware.bin")),
    ]
    for _, _, path in parts:
        if not os.path.exists(path):
            sys.exit(f"missing {path}: run `pio run` first")
    fw = {
        "version": fw_version(),
        "built": datetime.datetime.fromtimestamp(os.path.getmtime(parts[3][2])).strftime("%Y-%m-%d %H:%M"),
        "parts": [{"name": n, "address": a, "b64": base64.b64encode(open(p, "rb").read()).decode()} for n, a, p in parts],
    }

    # esptool-js ships as an ES module; wrap it so it can live in a classic inline <script>.
    bundle = open(os.path.join(HERE, "vendor", "esptool-js-0.5.7.bundle.js")).read()
    m = re.search(r"export\s*\{([^}]*)\}\s*;?\s*$", bundle)
    if not m:
        sys.exit("unexpected esptool-js bundle format")
    names = ",".join(f"{pub.strip()}:{loc.strip()}" for loc, pub in (x.split(" as ") for x in m.group(1).split(",")))
    bundle = "/* esptool-js 0.5.7, Apache-2.0, https://github.com/espressif/esptool-js */\n(()=>{" + \
        bundle[:m.start()] + f";window.esptool={{{names}}};}})();"
    bundle = bundle.replace("</script", "<\\/script")

    html = open(os.path.join(HERE, "station.html")).read()
    html = html.replace("/*@@ESPTOOL@@*/", bundle)
    html = html.replace("/*@@FIRMWARE@@*/", "const FIRMWARE = " + json.dumps(fw) + ";")
    pcb_path = sys.argv[1] if len(sys.argv) > 1 else PCB_FILE
    if os.path.exists(pcb_path):
        svg, meta = pcb_svg.build(pcb_path)
        meta["svg"] = svg
        html = html.replace("/*@@PCB@@*/", "const PCB = " + json.dumps(meta, separators=(",", ":")) + ";")
        print(f"PCB view from {pcb_path} ({len(meta['parts'])} footprints)")
    else:
        print(f"note: {pcb_path} not found, page built without the PCB view")
    os.makedirs(os.path.join(HERE, "dist"), exist_ok=True)
    out = os.path.join(HERE, "dist", "ptl-rail-test-station.html")
    open(out, "w").write(html)
    print(f"{out}  ({os.path.getsize(out) // 1024} KB, firmware {fw['version']})")


if __name__ == "__main__":
    main()
