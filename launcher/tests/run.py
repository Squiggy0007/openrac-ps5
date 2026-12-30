#!/usr/bin/env python3
"""Compares the launcher's rules with OpenRAC's own: python3 tests/run.py OPENRAC_DIR BUILD_DIR

Only synthetic disc images, never a real one. SPDX-License-Identifier: GPL-3.0-or-later"""
import hashlib
import json
import os
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

ROOT, BUILD = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
sys.path[:0] = [str(ROOT / "tools")]
import bundle_standalone  # noqa: E402
import extractor  # noqa: E402
from openrac_common import iso9660  # noqa: E402
from test_openrac import image  # noqa: E402

MINIMUM = 40 * 2048
failed = 0


def check(name, mine, theirs):
    global failed
    good = mine == theirs
    failed += not good
    print(("good   " if good else "FAILED ") + name + ("" if good else f"\n  launcher: {mine}\n  OpenRAC:  {theirs}"))


def run(tools, data, *args):
    env = dict(os.environ, OPENRAC_TOOLS=str(tools), OPENRAC_DATA=str(data), OPENRAC_APP=str(data), OPENRAC_MIN_IMAGE=str(MINIMUM))
    done = subprocess.run([BUILD / "openrac-launcher-test", *map(str, args)], env=env, capture_output=True, text=True)
    if done.returncode:
        sys.exit(done.stdout + done.stderr)
    return done.stdout.splitlines()


def fill(text, disc, data):
    return text.replace("{disc}", disc).replace("{data}", data).replace("{jobs}", "0").replace("{version}", "V")


with tempfile.TemporaryDirectory() as tmp:
    tmp = Path(tmp)
    data = tmp / "data"
    data.mkdir()
    # Copies of the game.json files whose known boots are made up here, one per build.
    tools = tmp / "tools"
    (tools / "launcher").mkdir(parents=True)
    raw = json.loads((ROOT / "launcher/actions.json").read_text())
    (tools / "launcher/actions.json").write_text(json.dumps(raw))
    boots, known, held = {}, {}, set()
    for f in sorted((ROOT / "games").glob("*/game.json")):
        game = json.loads(f.read_text())
        if game.get("unready"):
            held.add((game["id"], "play"))
        for name, v in game["versions"].items():
            boot = b"\x7fELF" + f"{game['id']}/{name}".encode() * 4000
            boots[f"{game['id']}/{name}"] = (v["serial"], boot)
            v["boot"] = ({"sha1": hashlib.sha1(boot).hexdigest()} if "sha1" in v["boot"] else {"sha256": hashlib.sha256(boot).hexdigest()})
            known.setdefault(v["serial"], []).append((f"{game['id']}/{name}", v["boot"]))
        to = tools / "games" / f.parent.name
        to.mkdir(parents=True)
        (to / "game.json").write_text(json.dumps(game))

    images = tmp / "images"
    images.mkdir()

    def disc(name, files):
        (images / name).write_bytes(image(files))

    def cnf(serial, text="BOOT2 = cdrom0:\\{};1\r\nVER = 1.00\r\n"):
        return text.format(serial).encode()

    pad = {"PAD.BIN": bytes(MINIMUM)}
    for key, (serial, boot) in boots.items():
        disc(key.replace("/", "-") + ".iso", {"SYSTEM.CNF": cnf(serial), serial: boot, **pad})
    serial, boot = boots["rac1/ntsc"]
    disc("changed boot.iso", {"SYSTEM.CNF": cnf(serial), serial: boot + b"x", **pad})
    disc("other game.iso", {"SYSTEM.CNF": cnf("SLUS_123.45"), "SLUS_123.45": boot, **pad})
    disc("no cnf.iso", {serial: boot, **pad})
    disc("no boot.iso", {"SYSTEM.CNF": cnf(serial), **pad})
    disc("small letters.iso", {"SYSTEM.CNF": cnf(serial, "boot2=cdrom0:\\{};1\n"), serial: boot, **pad})
    disc("ps1.iso", {"SYSTEM.CNF": cnf(serial, "BOOT = cdrom:\\{};1\n"), serial: boot, **pad})
    (images / "not a disc.iso").write_bytes(bytes(MINIMUM * 2))
    (images / "too small.iso").write_bytes(b"x" * 100)

    def theirs(path):
        """extractor.extract's own steps as far as knowing the build."""
        try:
            extractor.check_image_file(path, MINIMUM)
            serial = iso9660.boot_serial(path)
            if not serial or serial not in known:
                return ""
            boot = iso9660.read(path, serial)
        except Exception:
            return ""
        sha1, sha256 = hashlib.sha1(boot).hexdigest(), hashlib.sha256(boot).hexdigest()
        return next((key for key, want in known[serial] if extractor.boot_matches(want, sha1, sha256)), "")

    files = sorted(images.iterdir())
    said = run(tools, data, "identify", *files)
    for f, line in zip(files, said):
        key, why = line.split("|", 1)
        check(f"identify {f.name}" + (f" ({why})" if why else ""), key, theirs(f))
        if not key and not why:
            check(f"{f.name}: a reason is given", why, "some reason")

    # What each action runs, from the source's actions.json and from a bundle's.
    bundled = bundle_standalone.player_actions()
    results = {}
    for name, source in (("source", raw), ("bundle", bundled)):
        (tools / "launcher/actions.json").write_text(json.dumps(source))
        results[name] = {tuple(l.split(" ", 2)[:2]): l.split(" ", 2)[2] for l in run(tools, data, "plans")}
    for key, actions in bundled["versions"].items():
        game, version = key.split("/")
        folder = f"{data}/active/{game}/data"
        for a in actions:
            if a["id"] not in ("disc-files", "port-levels", "probe-bake", "play") or a.get("state") == "planned" or (key, a["id"]) not in results["bundle"]:
                continue
            want = [str(tools / x) if x.startswith("assets/") else x for x in (fill(x, "/disc.iso", folder) for x in a.get("args", []))]
            for name in results:
                mine = results[name][(key, a["id"])].split(" ")
                if (game, a["id"]) in held:
                    check(f"{key} {a['id']}: held back, as its game.json says", mine, ["-"])
                elif name == "bundle":
                    check(f"{key} {a['id']} from a bundle's actions.json", mine, want)
                else:  # the bundle writes the same words in another order
                    check(f"{key} {a['id']} from OpenRAC's actions.json", sorted(mine), sorted(want))

    # Texture packs made for PCSX2: the RAC-RS app's are used where they are, one is on at a time.
    def packs(key, *args):
        return run(tools, data, "packs", key, *args)

    def put(path, content):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(content)

    name = "0123456789abcdef-00000000000000ff-00005993"
    dxt, bc7 = (b"DDS " + bytes(76) + b"\4\0\0\0" + kind + bytes(60) for kind in (b"DXT5", b"DX10"))
    beside = tmp / "rac-ps5"
    put(beside / f"mods/hd/textures/world/{name}.dds", dxt)
    put(beside / "mods/hd/mod.json", b'{"name": "HD pack"}')
    put(beside / f"rac2/mods/gc/textures/{name}.dds", bc7)
    with zipfile.ZipFile(tmp / "SCUS-97199 Mine.zip", "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr(f"Mine/replacements/{name}.png", b"picture" * 1000)
        z.writestr("Mine/readme.txt", "no picture")
    put(data / "packs/SCUS-97199 Mine.zip", (tmp / "SCUS-97199 Mine.zip").read_bytes())
    hd = str(beside / "mods/hd/textures")
    first = packs("rac1/ntsc", "list")
    check("packs: RAC-RS's shows, with its name", [l for l in first if l.startswith("pack|")], [f"pack|{hd}|HD pack|0|"])
    check("packs: the archive in the folder", [l for l in first if l.startswith("archive|")], ["archive|SCUS-97199 Mine.zip"])
    check("packs: none for the European disc", [l for l in packs("rac1/pal", "list") if l.startswith(("pack|", "archive|"))], [])
    check("packs: another disc's archive and pack are not Going Commando's", [("gc/textures" in l, "BC7" in l) for l in packs("rac2/ntsc2", "list") if l.startswith(("pack|", "archive|"))], [(True, True)])
    put(data / "settings/rac1-ntsc.ini", b"vsync = 1\ntexture_pack = 0\n")
    check("packs: on", packs("rac1/ntsc", "use", hd)[1], f"on|{hd}")
    check("packs: the game's own switch with it", (data / "settings/rac1-ntsc.ini").read_text(), "vsync = 1\ntexture_pack = 1\n")
    check("packs: what the game's start reads", (data / "settings/rac1-ntsc.texture-pack").read_text(), hd + "\n")
    said = packs("rac1/ntsc", "install", data / "packs/SCUS-97199 Mine.zip")
    mine = data / "pcsx2_texture_packs/SCUS97199/scus-97199-mine/textures"
    check("packs: installed", (any(l.startswith("status|0") for l in said), [f.name for f in mine.rglob("*") if f.is_file()] == ["levels.pack"] and f"Mine/replacements/{name}.png".encode() in (mine / "levels.pack").read_bytes(), f"pack|{mine}|SCUS-97199 Mine|1|" in said), (True, True, True))
    packs("rac1/ntsc", "use", mine)
    check("packs: RAC-RS's cannot be deleted here", (packs("rac1/ntsc", "remove", hd)[0][:8], Path(hd).exists()), ("status|1", True))
    check("packs: its own can, and is off then", (packs("rac1/ntsc", "remove", mine)[:2], mine.parent.exists()), (["status|0 ", "on|"], False))
print("all good" if not failed else f"{failed} differ")
sys.exit(1 if failed else 0)
