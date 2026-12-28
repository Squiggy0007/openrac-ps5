"""Puts a downloaded version of the app in the place of this one. SPDX-License-Identifier: GPL-3.0-or-later
    ps5_update.py ZIP APP TITLE_ID [FOLDER...]     APP: the app's folder as the app sees it; FOLDER: where apps are kept
What is the same stays. The rest is written beside, checked, then changed over by renaming: a run that stops before that
changes nothing, and one that fails in the middle takes everything back."""
import json
import os
import sys
import time
import zipfile
import zlib

SPARE = ".update"


def say(text):
    print(text, flush=True)


def fail(text):
    say(f"error 7001: {text}")
    sys.exit(1)


def app_folder(app, title, places):
    """Where the app really is: a file made there shows in the app's own view of itself."""
    tried = []
    for place in places:
        folder = os.path.join(place, title)
        if not os.path.isfile(os.path.join(folder, "eboot.bin")):
            continue
        name = f".here-{int(time.time())}"
        mark = os.path.join(folder, name)
        try:
            with open(mark, "w") as f:
                f.write(title)
        except OSError as e:
            tried.append(f"{folder}: {e.strerror}")
            continue
        try:
            if os.path.isfile(os.path.join(app, name)):
                return folder
            tried.append(f"{folder} is another copy")
        finally:
            os.remove(mark)
    fail("the app's own folder was not found" + (f" ({'; '.join(tried)})" if tried else "") + ". Install the new version as you did the first one.")


def crc(path):
    value = 0
    with open(path, "rb", buffering=0) as f:
        while part := f.read(4 << 20):
            value = zlib.crc32(part, value)
    return value


def remove_tree(path):
    for name in os.listdir(path) if os.path.isdir(path) else ():
        full = os.path.join(path, name)
        remove_tree(full) if os.path.isdir(full) else os.remove(full)
    if os.path.isdir(path):
        os.rmdir(path)


def make_dirs(path):
    if path and not os.path.isdir(path):
        make_dirs(os.path.dirname(path))
        os.mkdir(path, 0o777)


def main():
    source, app, title, *places = sys.argv[1:]
    root = app_folder(app, title, places)
    spare = os.path.join(root, SPARE)
    remove_tree(spare)
    new, old = os.path.join(spare, "new"), os.path.join(spare, "old")
    with zipfile.ZipFile(source) as z:
        start = title + "/"
        wanted = {}
        for i in z.infolist():
            if i.is_dir():
                continue
            name = i.filename[len(start):]
            if not i.filename.startswith(start) or not name or name.startswith("/") or "\\" in name or ".." in name.split("/") or name.split("/")[0] == SPARE:
                fail(f"{i.filename} does not belong in the app")
            wanted[name] = i
        for need in ("eboot.bin", "sce_sys/param.json", "launcher/build.json"):
            if need not in wanted:
                fail(f"the download has no {need}")
        if json.loads(z.read(wanted["sce_sys/param.json"]))["titleId"] != title:
            fail("the download is another app")
        # What this version brought and the next one has not: only files of its own list, never the player's.
        own = os.path.join(root, "launcher/files.json")
        listed = json.load(open(own)) if os.path.isfile(own) else []
        gone = [n for n in listed if n not in wanted and not n.startswith("/") and ".." not in n.split("/") and os.path.isfile(os.path.join(root, n))]
        changed = []
        for name, i in wanted.items():
            there = os.path.join(root, name)
            if not (os.path.isfile(there) and os.path.getsize(there) == i.file_size and crc(there) == i.CRC):
                changed.append((name, i))
        total, done, shown = sum(i.file_size for _, i in changed), 0, 0.0
        say(f"openrac-total: {total}")
        say(f"{len(changed)} of {len(wanted)} files are new, {total >> 20} MB; {len(gone)} go")
        for name, i in changed:
            to = os.path.join(new, name)
            make_dirs(os.path.dirname(to))
            with z.open(i) as a, open(to, "wb", buffering=0) as b:     # zipfile checks each file's CRC as it ends
                while part := a.read(4 << 20):
                    view = memoryview(part)
                    while view:
                        view = view[b.write(view):]
                    done += len(part)
                    if time.monotonic() - shown > 0.25:
                        shown = time.monotonic()
                        say(f"openrac-copied: {done}")
            if os.path.getsize(to) != i.file_size:
                fail(f"{name} was not written whole")
            os.chmod(to, 0o777)
    # The change-over. The program that runs is moved aside, not written over: it goes on from there until the restart.
    say("openrac-point-of-no-return")
    time.sleep(0.6)     # a Stop pressed just before still ends it here, with nothing changed
    names = [n for n, _ in changed]
    names.sort(key=lambda n: (n == "launcher/build.json", n == "eboot.bin"))    # the version's own file last
    moved, placed = [], []
    try:
        for name in names + gone:
            there = os.path.join(root, name)
            if os.path.isfile(there):
                kept = os.path.join(old, name)
                make_dirs(os.path.dirname(kept))
                os.rename(there, kept)
                moved.append(name)
            if name not in gone:
                make_dirs(os.path.dirname(there))
                os.rename(os.path.join(new, name), there)
                placed.append(name)
    except OSError as e:
        say(f"{name}: {e.strerror}; everything goes back")
        for name in reversed(placed):
            os.rename(os.path.join(root, name), os.path.join(new, name))
        for name in reversed(moved):
            os.rename(os.path.join(old, name), os.path.join(root, name))
        fail(f"the files could not be changed over ({e.strerror}). This version is as it was.")
    os.remove(source)
    say("the new version is in place")


if __name__ == "__main__":
    main()
