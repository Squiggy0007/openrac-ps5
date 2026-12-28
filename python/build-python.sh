#!/bin/bash
# CPython 3.14 for the PS5, as a static library with its C modules inside. SPDX-License-Identifier: GPL-3.0-or-later
#   build-python.sh CPYTHON_SOURCE HOST_PYTHON BUILD_DIR     HOST_PYTHON: the same version, built for this computer
# Makes BUILD_DIR/libpython3.14.a, BUILD_DIR/pyconfig.h and BUILD_DIR/python314.zip (the standard library the set-up scripts need).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; . "$HERE/../ps5/env.sh"
SRC="$(cd "$1" && pwd)"; HOSTPY="$2"; mkdir -p "$3"; OUT="$(cd "$3" && pwd)"; Z="$PS5_VULKAN_DIR/.deps/native/zlib/root/usr"
# configure knows no cross build for FreeBSD, which the console's C library is closest to
python3 - "$SRC/configure" "$OUT/configure-ps5" <<'PY'
import sys
s = open(sys.argv[1]).read()
s = s.replace('\t*-*-vxworks*)\n', '\t*-*-freebsd*)\n\t\tac_sys_system=FreeBSD\n\t\t;;\n\t*-*-vxworks*)\n', 1)
i = s.index('\t*-*-vxworks*)\n', s.index('_host_ident=$host_cpu'))
s = s[:i] + '\t*-*-freebsd*)\n\t\t_host_ident=$host_cpu\n\t\t;;\n' + s[i:]
open(sys.argv[2], 'w').write(s)
PY
# a file that is not there: the console has other errors for it than FileNotFoundError
sed -i 's/except (FileNotFoundError, PermissionError):/except OSError:/' "$SRC/Modules/getpath.py"
# whether a file stays open in a program this one starts: an app starts none, and the console refuses the question
python3 - "$SRC/Python/fileutils.c" <<'PY'
import re, sys
s = open(sys.argv[1]).read()
if "OPENRAC_PS5" not in s:
    s, n = re.subn(r"(\n(?:static int\n)?(get|set)_inheritable\([^)]*\)\n\{\n)", lambda m: m[1] + "#ifdef OPENRAC_PS5\n    return 0;\n#endif\n", s)
    assert n == 2, n
    open(sys.argv[1], "w").write(s)
PY
# small objects from each interpreter's own store (no lock), its blocks from the app's malloc: plain mmap has little to give
sed -i 's/^#  elif defined(HAVE_MMAP)$/#  elif defined(HAVE_MMAP) \&\& !defined(OPENRAC_PS5)/' "$SRC/Objects/obmalloc.c"; grep -q 'HAVE_MMAP) && !defined(OPENRAC_PS5)' "$SRC/Objects/obmalloc.c"
cp "$OUT/configure-ps5" "$SRC/configure-ps5"; chmod +x "$SRC/configure-ps5"
cat > "$OUT/config.site" <<'S'
ac_cv_file__dev_ptmx=no
ac_cv_file__dev_ptc=no
ac_cv_buggy_getaddrinfo=no
ac_cv_little_endian_double=yes
ac_cv_working_tzset=yes
ac_cv_posix_semaphores_enabled=no
ac_cv_broken_sem_getvalue=yes
ac_cv_func_dlopen=no
ac_cv_func_memfd_create=no
ac_cv_func_setresuid=no
ac_cv_func_setresgid=no
ac_cv_func_getresuid=no
ac_cv_func_getresgid=no
ac_cv_func_posix_openpt=no
ac_cv_func_lchflags=no
ac_cv_func_fpathconf=no
ac_cv_func_closefrom=no
ac_cv_func_close_range=no
ac_cv_func_setuid=no
ac_cv_func_setgid=no
ac_cv_func_seteuid=no
ac_cv_func_setegid=no
ac_cv_func_setreuid=no
ac_cv_func_setregid=no
ac_cv_func_setgroups=no
ac_cv_func_initgroups=no
ac_cv_func_chroot=no
ac_cv_func_mknod=no
ac_cv_func_mkfifo=no
ac_cv_func_mkfifoat=no
ac_cv_func_mknodat=no
ac_cv_func_getlogin=no
ac_cv_func_openpty=no
ac_cv_func_login_tty=no
ac_cv_func_fork=no
ac_cv_func_fork1=no
ac_cv_func_vfork=no
ac_cv_func_forkpty=no
ac_cv_func_posix_spawn=no
ac_cv_func_posix_spawnp=no
ac_cv_func_execv=no
ac_cv_func_fexecve=no
ac_cv_func_system=no
ac_cv_func_sigaltstack=no
ac_cv_func_pthread_getname_np=no
ac_cv_func_getentropy=yes
ac_cv_func_getrandom=no
ac_cv_header_libintl_h=no
ac_cv_header_execinfo_h=no
ac_cv_header_link_h=no
S
cd "$OUT"
export CONFIG_SITE="$OUT/config.site" PS5_PAYLOAD_SDK MODULE_BUILDTYPE=static ZLIB_CFLAGS="-I$Z/include" ZLIB_LIBS="$Z/lib/libz.a"
B="$PS5_PAYLOAD_SDK/bin"; F="-O2 -march=x86-64-v3 -mtune=znver2 -ffunction-sections -fdata-sections -fno-builtin-wcslen -DOPENRAC_PS5=1 -include $HERE/ps5_python.h"
off=(); for m in _ssl _hashlib _ctypes _ctypes_test _curses _curses_panel readline _dbm _gdbm _sqlite3 _tkinter _lzma _bz2 _uuid _zstd _socket _posixshmem _multiprocessing _posixsubprocess \
  syslog grp termios resource fcntl nis ossaudiodev _scproxy _testcapi _testlimitedcapi _testinternalcapi _testbuffer _testimportmultiple _testmultiphase _testsinglephase _testexternalinspection _testclinic _testclinic_limited \
  xxlimited xxlimited_35 xxsubtype _xxtestfuzz _remote_debugging _interpqueues_off; do off+=("py_cv_module_$m=n/a"); done
[[ -f Makefile ]] || "$SRC/configure-ps5" --srcdir="$SRC" --host=x86_64-unknown-freebsd11 --build=x86_64-pc-linux-gnu --with-build-python="$HOSTPY" --disable-shared --without-ensurepip --with-pymalloc \
  --disable-test-modules --disable-ipv6 --without-doc-strings --with-libc= --with-libm= CC="$B/prospero-clang" CXX="$B/prospero-clang++" AR="$B/prospero-ar" RANLIB="$B/prospero-ranlib" READELF=llvm-readelf-18 \
  CFLAGS="$F" "${off[@]}" > configure.log 2>&1 || { tail -20 configure.log; exit 1; }
make -j"${JOBS:-$(nproc)}" libpython3.14.a > make.log 2>&1 || { grep -nE "error:|Error" make.log | head -30; exit 1; }
make -j"${JOBS:-$(nproc)}" Modules/_decimal/libmpdec/libmpdec.a Modules/expat/libexpat.a >> make.log 2>&1
# one archive with everything the modules use, and the runner (py_run.c)
"$B/prospero-clang" -std=gnu11 -O2 -Wall -DOPENRAC_PS5=1 -fno-plt -fno-stack-protector -I"$SRC/Include" -I"$OUT" -c "$HERE/py_run.c" -o "$OUT/py_run.o"
rm -f libps5python.a; printf 'create libps5python.a\naddlib libpython3.14.a\naddlib Modules/_decimal/libmpdec/libmpdec.a\naddlib Modules/expat/libexpat.a\naddlib %s\naddmod py_run.o\n%ssave\nend\n' "$Z/lib/libz.a" \
  "$(ls Modules/_hacl/*.o | sed 's/^/addmod /')
" | llvm-ar-18 -M
ls -la libps5python.a
