# Runs one of OpenRAC's own scripts inside the PS5 app. SPDX-License-Identifier: GPL-3.0-or-later
#
# An app has one process, no shell and no links between files. The scripts are left as they are; what they ask of the
# system and cannot have here is answered in this file:
#   - their output goes to the launcher, a line at a time;
#   - levels are read by several interpreters of this process instead of several processes;
#   - the disc image is not kept a second time beside its files (the launcher has it, and the games never read it).
import errno
import io
import json
import os
import sys
import types

import _ps5host


class Output(io.TextIOBase):
    """The launcher's log."""
    encoding = "utf-8"
    errors = "replace"

    def writable(self):
        return True

    def write(self, text):
        _ps5host.write(text)
        return len(text)


def _missing(*_args, **_kwargs):
    raise OSError("a PS5 app starts no other programs")


def _file_answers():
    """The console answers EINVAL, not ENOENT, when a file to delete is not there, and opens no folders as files."""
    import pathlib
    import shutil

    def missing_said(function):
        def call(path, *args, **kwargs):
            try:
                return function(path, *args, **kwargs)
            except FileNotFoundError:
                raise
            except OSError as e:
                if not kwargs and not os.path.lexists(path):
                    raise FileNotFoundError(errno.ENOENT, os.strerror(errno.ENOENT), path) from e
                raise
        return call

    if getattr(os, "_ps5_answers", False):
        return
    os._ps5_answers = True
    os.unlink = missing_said(os.unlink)
    os.remove = missing_said(os.remove)
    os.rmdir = missing_said(os.rmdir)
    shutil._rmtree_impl = shutil._rmtree_unsafe     # by names

    def counted(function):
        def call(*args, **kwargs):
            _ps5host.made(1)
            return function(*args, **kwargs)
        return call

    pathlib.Path.write_bytes = counted(pathlib.Path.write_bytes)
    pathlib.Path.write_text = counted(pathlib.Path.write_text)


def prepare():
    """What each interpreter needs before it imports a script."""
    sys.stdout = sys.stderr = Output()
    _file_answers()
    import warnings
    warnings.filterwarnings("ignore", message=".*after-fork handler.*")     # nothing forks here
    spawn = types.ModuleType("_posixsubprocess")
    spawn.fork_exec = _missing
    sys.modules.setdefault("_posixsubprocess", spawn)
    import concurrent.futures
    pool = types.ModuleType("concurrent.futures.process")

    class ProcessPoolExecutor:
        def __init__(self, *_args, **_kwargs):
            raise NotImplementedError("no processes")

    pool.ProcessPoolExecutor = ProcessPoolExecutor
    pool.BrokenProcessPool = RuntimeError
    sys.modules["concurrent.futures.process"] = pool
    concurrent.futures.ProcessPoolExecutor = ProcessPoolExecutor


def watched(function, *args):
    """FUNCTION(*ARGS) in a level's interpreter: stopped when the player stops it, and where it is said when it takes long."""
    import os       # here: the other interpreter gets this function without its file
    import threading
    import time
    import _ps5host
    began = time.monotonic()
    me = threading.get_ident()
    over = threading.Event()
    what = f"{function.__name__} {next((a for a in args if isinstance(a, int)), '')}".strip()
    if args[1:] and isinstance(args[1], dict) and "id" in args[1]:
        what = f"{function.__name__} {args[1]['id']}"

    def watch():
        said = 0
        while not over.wait(0.5):
            if _ps5host.cancelled():
                _ps5host.interrupt(me)
                over.wait(1)
            elif time.monotonic() - began > 60 * (said + 1) and said < 10:
                said += 1
                frame, where = _ps5host.frame(me), []
                while frame and len(where) < 8:
                    where.append(f"{os.path.basename(frame.f_code.co_filename)}:{frame.f_lineno} {frame.f_code.co_name}")
                    frame = frame.f_back
                print(f"  slow: {what}, {time.monotonic() - began:.0f} s: " + " < ".join(where), flush=True)

    watcher = threading.Thread(target=watch)
    watcher.start()
    try:
        return function(*args)
    except Exception:
        import traceback
        print(f"  {what} failed:\n{traceback.format_exc()}", flush=True)
        raise
    finally:
        over.set()
        watcher.join()
        print(f"  {what}: {time.monotonic() - began:.1f} s", flush=True)


def level_pool(jobs, _script=None):
    import threading
    from concurrent.futures import InterpreterPoolExecutor, ThreadPoolExecutor
    threading.stack_size(32 << 20)
    # Deadlocked's 50 levels are the largest: with 13 at once the memory was gone after 31 of them.
    if any("/rac4/" in a for a in sys.argv):
        jobs = min(jobs, 8)

    over = threading.Event()

    def tell():     # the launcher shows it: the first levels are whole only after minutes
        last = 0
        while not over.wait(1):
            if (n := _ps5host.made(0)) != last:
                last = n
                print(f"openrac-files: {n}", flush=True)

    # An interpreter of its own for each level: one that goes on to the next keeps memory of the last.
    def alone(function, *args):
        with InterpreterPoolExecutor(1, initializer=prepare) as one:
            return one.submit(watched, function, *args).result()

    class Levels(ThreadPoolExecutor):
        def submit(self, function, /, *args):
            return super().submit(alone, function, *args)

        def shutdown(self, *args, **kwargs):
            super().shutdown(*args, **kwargs)
            over.set()

    threading.Thread(target=tell).start()

    return Levels(jobs)


def patch_files():
    from openrac_common import files
    link = files._link

    def _link(source, dest, target):
        how = link(source, dest, target)
        if how is None and os.path.basename(dest) == "disc.iso":
            how = "left where it is"
        return how

    files._link = _link


def read_where_it_is(x):
    """extractor.py's extract(), for a console: every file of the disc is checked as there, but only the small ones are written.
    The game reads the disc through sectors.tsv, which names files of this folder; here it names one, disc.iso, and disc.link says
    which image of the player's that is (ps5/shell/pack.c). A copy took 4 GB and half an hour."""
    import time
    small = 32 << 20

    def extract(image, game, proj, minimum=x.MIN_IMAGE_SIZE, boot_only=False, link_image=False):
        x.check_image_file(image, minimum)
        entries = x.files_of(image)
        serial = x.iso9660.boot_serial(image)
        print(f"{image.name}: {len(entries)} files on the disc, boot executable {serial}")
        iso_data = proj / "iso_data"
        temp, final = iso_data / "_temp", iso_data / game
        if temp.exists():
            x.shutil.rmtree(temp)
        temp.mkdir(parents=True)
        memory = memoryview(bytearray(8 << 20))
        hashes, done, reading, checking, shown = {}, 0, 0.0, 0.0, 0.0
        clock = time.monotonic
        with open(image, "rb", buffering=0) as f:
            for path, lba, size in entries:
                f.seek(lba * x.SECTOR)
                h, left, kept = x.hashlib.sha1(), size, []
                while left:
                    a = clock()
                    n = f.readinto(memory[:min(left, len(memory))])
                    if not n:
                        raise x.ExtractError(4020, f"{path} runs past the end of the image")
                    b = clock()
                    h.update(memory[:n])
                    reading += b - a
                    checking += clock() - b
                    if size <= small:
                        kept.append(bytes(memory[:n]))
                    left -= n
                    done += n
                    if b - shown > 0.25:
                        shown = b
                        print(f"openrac-copied: {lba * x.SECTOR + size - left}", flush=True)
                if size <= small:
                    (temp / path).parent.mkdir(parents=True, exist_ok=True)
                    (temp / path).write_bytes(b"".join(kept))
                hashes[path] = h.hexdigest()
        print(f"  {done >> 20} MB checked: reading {reading:.1f} s, checking {checking:.1f} s", flush=True)
        try:
            boot = temp / serial if serial else None
            boot_sha256 = x.digest.sha256(boot) if boot and boot.is_file() else None
            g, name, version = x.validate(game, serial, hashes.get(serial or ""), hashes, boot_sha256)
        except x.ExtractError as e:
            if e.code in (4001, 4002, 4011, 4012):
                x.print_new_build(serial, hashes.get(serial or ""), hashes)
            x.shutil.rmtree(temp)
            raise
        print(f"validated: {g['title']} ({version['region']}, {serial}), boot executable SHA-1 matches games/{game}/game.json")
        try:
            x.disc_files.unpack_programs(game, temp, boot=serial)
        except ValueError as e:
            x.shutil.rmtree(temp)
            raise x.ExtractError(4012, str(e)) from e
        sectors = image.stat().st_size // x.SECTOR
        x.disc_files.write_map([x.disc_files.Piece(0, sectors, sectors * x.SECTOR, "disc.iso")], temp)
        (temp / "disc.link").write_text(f"{image}\n" + "".join(
            f"{lba * x.SECTOR}\t{size}\t{path}\n" for path, lba, size in entries if size > small), encoding="utf-8")
        info = [{"serial": serial, "version": f"{game}/{name}", "elf_sha1": hashes[serial], "files": len(hashes),
                 "contents": x.contents_hash(hashes), "image": image.name}]
        (temp / "buildinfo.json").write_text(json.dumps(info, indent=2) + "\n")
        if final.exists():
            n = 0       # its thousands of files are removed by the launcher when it starts, beside everything else
            while (iso_data / f".{game}-old{n}").exists():
                n += 1
            os.rename(final, iso_data / f".{game}-old{n}")
        temp.rename(final)
        _ps5host.mount(str(final))
        print(f"set up in {final}, read from {image}")
        return info[0]

    x.extract = extract


def levels_in_memory(module, dest):
    """extract.py builds the levels in a folder beside their place, then renames it: that folder is kept in memory, and the rename
    writes one file in place of 16000 (ps5/shell/pack.c)."""
    import tempfile
    port = os.path.dirname(os.path.abspath(dest))
    if _ps5host.memory(os.path.join(port, ".in-memory-")):
        made = tempfile.mkdtemp
        copy = types.ModuleType("tempfile")
        copy.__dict__.update(tempfile.__dict__)
        copy.mkdtemp = lambda suffix=None, prefix=None, dir=None: made(suffix, ".in-memory-", port)
        module.tempfile = copy
    publish = module.publish
    clock = __import__("time").monotonic

    def timed(path, build, *args, **kwargs):
        ended = []

        def building(folder):
            build(folder)
            ended.append(clock())
            print("  finishing the levels' file", flush=True)

        try:
            out = publish(path, building, *args, **kwargs)
        except OSError:
            print(f"  the levels' file: {_ps5host.why()}", flush=True)
            raise
        if why := _ps5host.why():
            print(f"  the levels' file: {why}", flush=True)
        pack = os.path.join(out, "levels.pack")
        size = os.stat(pack).st_size >> 20 if os.path.exists(pack) else 0
        print(f"  written in {clock() - ended[0]:.0f} s, {size} MB in one file", flush=True)
        return out

    module.publish = timed


def check_folders(root):
    """The scripts find their lists by searching folders; says what the system answers when that finds nothing."""
    import pathlib
    games = os.path.join(root, "games")
    if any(pathlib.Path(games).glob("*/game.json")):
        return
    print(f"folder check: nothing found in {games}")
    for what, ask in (("listdir", lambda: os.listdir(games)),
                      ("scandir", lambda: [(e.name, e.path, e.inode(), e.is_dir(), e.is_dir(follow_symlinks=False)) for e in os.scandir(games)]),
                      ("stat", lambda: os.stat(games + "/rac1/game.json")),
                      ("lstat", lambda: os.lstat(games + "/rac1/game.json")),
                      ("lexists", lambda: os.path.lexists(games + "/rac1/game.json")),
                      ("iterdir", lambda: [str(p) for p in pathlib.Path(games).iterdir()]),
                      ("glob *", lambda: [str(p) for p in pathlib.Path(games).glob("*")]),
                      ("glob */", lambda: [str(p) for p in pathlib.Path(games).glob("*/")])):
        try:
            print(f"  {what}: {ask()}")
        except BaseException as e:
            print(f"  {what}: {e!r}")


def run(root, script, args):
    """SCRIPT, a path below ROOT, as `python SCRIPT ARGS...`; its exit status."""
    prepare()
    path = os.path.join(root, script)
    name = os.path.splitext(os.path.basename(script))[0]
    sys.argv = [path, *args]
    sys.path.insert(0, os.path.dirname(path))
    try:
        check_folders(root)
        patch_files()
        import importlib.util
        spec = importlib.util.spec_from_file_location(name, path)
        module = importlib.util.module_from_spec(spec)
        sys.modules[name] = module
        spec.loader.exec_module(module)
        if name == "extractor":
            read_where_it_is(module)
        if hasattr(module, "worker_pool"):
            module.worker_pool = level_pool
            module.share_identical_files = lambda out: 0    # an app makes no links: it would read everything and change nothing
        import time
        levels = name == "extract" and len(args) > 2 and args[0] == "port"
        if levels:
            os.makedirs(os.path.dirname(args[2]), exist_ok=True)
            levels_in_memory(module, args[2])
        began = time.monotonic()
        status = module.main()
        if levels and not status:
            print(f"  {_ps5host.made(0)} files made", flush=True)
        print(f"{script}: {time.monotonic() - began:.0f} s, {os.cpu_count()} processors", flush=True)
    except SystemExit as e:
        status = e.code
        if isinstance(status, str):
            print(status, file=sys.stderr)
            status = 1
    except KeyboardInterrupt:
        print("stopped", file=sys.stderr)
        status = 130
    except BaseException:
        import traceback
        traceback.print_exc()
        status = 1
    return int(status or 0)
