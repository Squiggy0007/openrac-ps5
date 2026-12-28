# Runs one of OpenRAC's own scripts inside the PS5 app. SPDX-License-Identifier: GPL-3.0-or-later
#
# An app has one process, no shell and no links between files. The scripts are left as they are; what they ask of the
# system and cannot have here is answered in this file:
#   - their output goes to the launcher, a line at a time;
#   - levels are read by several interpreters of this process instead of several processes;
#   - the disc image is not kept a second time beside its files (the launcher has it, and the games never read it).
import io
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


def prepare():
    """What each interpreter needs before it imports a script."""
    sys.stdout = sys.stderr = Output()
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
    finally:
        over.set()
        watcher.join()
        print(f"  {what}: {time.monotonic() - began:.1f} s", flush=True)


def level_pool(jobs, _script=None):
    import threading
    from concurrent.futures import InterpreterPoolExecutor
    threading.stack_size(32 << 20)

    class Levels(InterpreterPoolExecutor):
        def submit(self, function, /, *args):
            return super().submit(watched, function, *args)

    return Levels(jobs, initializer=prepare)


def patch_files():
    from openrac_common import files
    link = files._link

    def _link(source, dest, target):
        how = link(source, dest, target)
        if how is None and os.path.basename(dest) == "disc.iso":
            how = "left where it is"
        return how

    files._link = _link

    # The disc's data copied as disc_files does, into one piece of memory used again, and timed.
    import time
    from openrac_common import disc_files
    memory = memoryview(bytearray(disc_files.COPY_BLOCK))
    spent = {"read": 0.0, "write": 0.0, "files": 0.0, "bytes": 0, "count": 0, "said": 0, "shown": 0.0}

    def copy_range(src, offset, size, dest):
        clock = time.monotonic
        t = clock()
        dest.parent.mkdir(parents=True, exist_ok=True)
        src.seek(offset)
        left = size
        out = open(dest, "wb", buffering=0)
        spent["files"] += clock() - t
        with out:
            while left:
                t = clock()
                n = src.readinto(memory[:min(left, len(memory))])
                if not n:
                    raise ValueError(f"{dest.name} runs past the end of the image")
                now = clock()
                spent["read"] += now - t
                part = memory[:n]
                while part:
                    part = part[out.write(part):]
                spent["write"] += clock() - now
                left -= n
        spent["bytes"] += size
        spent["count"] += 1
        if clock() - spent["shown"] > 0.5:
            spent["shown"] = clock()
            print(f"openrac-copied: {spent['bytes']}", flush=True)
        if spent["bytes"] - spent["said"] >= 1 << 29:
            spent["said"] = spent["bytes"]
            print(f"  copied {spent['bytes'] >> 20} MB in {spent['count']} files: "
                  f"reading {spent['read']:.0f} s, writing {spent['write']:.0f} s, making files {spent['files']:.0f} s", flush=True)

    disc_files.copy_range = copy_range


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
        if hasattr(module, "worker_pool"):
            module.worker_pool = level_pool
        import time
        began = time.monotonic()
        status = module.main()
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
