/* OpenRAC's Python scripts, run inside the app (py_run.h). SPDX-License-Identifier: GPL-3.0-or-later */
#include <Python.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#ifdef __FreeBSD__
#include <sys/filio.h>
#endif
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "py_run.h"

#ifdef OPENRAC_PS5
/* the kit's C library has none */
void explicit_bzero(void *p, size_t n) { volatile unsigned char *b = p; while (n--) *b++ = 0; }
void arc4random_buf(void *, size_t);
int getentropy(void *p, size_t n) { arc4random_buf(p, n); return 0; }
#endif

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static void (*g_line)(void *, const char *);
static void *g_user;
static const volatile int *g_cancel;
static char g_text[4096];
static size_t g_used;

static void end_line(void)
{
    g_text[g_used] = 0;
    if (g_line) g_line(g_user, g_text);
    g_used = 0;
}

static PyObject *host_write(PyObject *self, PyObject *arg)
{
    (void)self;
    Py_ssize_t n;
    const char *s = PyUnicode_AsUTF8AndSize(arg, &n);
    char *copy = NULL;
    if (!s) {   /* a file name that is not UTF-8 */
        PyErr_Clear();
        PyObject *b = PyUnicode_AsEncodedString(arg, "utf-8", "replace");
        if (!b) return NULL;
        n = PyBytes_GET_SIZE(b);
        copy = PyMem_RawMalloc((size_t)n + 1);
        if (copy) memcpy(copy, PyBytes_AS_STRING(b), (size_t)n);
        Py_DECREF(b);
        if (!copy) return PyErr_NoMemory();
        s = copy;
    }
    Py_BEGIN_ALLOW_THREADS
    pthread_mutex_lock(&g_lock);
    for (Py_ssize_t i = 0; i < n; i++) {
        if (s[i] == '\n' || s[i] == '\r') { if (g_used) end_line(); }
        else { g_text[g_used++] = s[i]; if (g_used == sizeof g_text - 1) end_line(); }
    }
    pthread_mutex_unlock(&g_lock);
    Py_END_ALLOW_THREADS
    PyMem_RawFree(copy);
    Py_RETURN_NONE;
}

static PyObject *host_cancelled(PyObject *self, PyObject *none) { (void)self; (void)none; return PyBool_FromLong(g_cancel && *g_cancel); }
static PyObject *host_interrupt(PyObject *self, PyObject *thread)
{
    (void)self;
    const unsigned long id = PyLong_AsUnsignedLong(thread);
    if (PyErr_Occurred()) return NULL;
    return PyLong_FromLong(PyThreadState_SetAsyncExc(id, PyExc_KeyboardInterrupt));
}

/* The frame a thread of this interpreter is at, or None (sys._current_frames also hands out other interpreters' frames). */
static PyObject *host_frame(PyObject *self, PyObject *thread)
{
    (void)self;
    const unsigned long id = PyLong_AsUnsignedLong(thread);
    if (PyErr_Occurred()) return NULL;
    for (PyThreadState *t = PyInterpreterState_ThreadHead(PyInterpreterState_Get()); t; t = PyThreadState_Next(t)) {
        if (t->thread_id != id) continue;
        PyObject *f = (PyObject *)PyThreadState_GetFrame(t);
        if (f) return f;
    }
    Py_RETURN_NONE;
}

/* Files the scripts made, all interpreters together: made(n) adds n and says how many. */
static _Atomic long g_made;
static PyObject *host_made(PyObject *self, PyObject *n)
{
    (void)self;
    const long add = PyLong_AsLong(n);
    if (PyErr_Occurred()) return NULL;
    return PyLong_FromLong((g_made += add));
}

/* What the scripts write below this prefix is kept in memory until its folder is renamed to its place (ps5/shell/pack.c). */
__attribute__((weak)) void pack_memory(const char *prefix);
static PyObject *host_memory(PyObject *self, PyObject *prefix)
{
    (void)self;
    const char *p = PyUnicode_AsUTF8(prefix);
    if (!p) return NULL;
    if (pack_memory) pack_memory(p);
    return PyBool_FromLong(pack_memory != NULL);
}

__attribute__((weak)) int pack_mount(const char *dir);
static PyObject *host_mount(PyObject *self, PyObject *dir)
{
    (void)self;
    const char *p = PyUnicode_AsUTF8(dir);
    if (!p) return NULL;
    return PyBool_FromLong(pack_mount && pack_mount(p));
}

__attribute__((weak)) const char *pack_why(void);
static PyObject *host_why(PyObject *self, PyObject *none) { (void)self; (void)none; return PyUnicode_DecodeLatin1(pack_why ? pack_why() : "", (Py_ssize_t)strlen(pack_why ? pack_why() : ""), NULL); }

static PyMethodDef g_methods[] = {{"why", host_why, METH_NOARGS, NULL}, {"mount", host_mount, METH_O, NULL}, {"memory", host_memory, METH_O, NULL}, {"made", host_made, METH_O, NULL}, {"frame", host_frame, METH_O, NULL}, {"write", host_write, METH_O, NULL}, {"cancelled", host_cancelled, METH_NOARGS, NULL}, {"interrupt", host_interrupt, METH_O, NULL}, {NULL, NULL, 0, NULL}};
static PyModuleDef_Slot g_slots[] = {{Py_mod_multiple_interpreters, Py_MOD_PER_INTERPRETER_GIL_SUPPORTED}, {0, NULL}};
static struct PyModuleDef g_module = {PyModuleDef_HEAD_INIT, "_ps5host", NULL, 0, g_methods, g_slots, NULL, NULL, NULL};
static PyObject *init_host(void) { return PyModuleDef_Init(&g_module); }

/* ---- cancelling: KeyboardInterrupt in the script, asked for again until it ends */
static volatile int g_running;
static int interrupt(void *p) { (void)p; if (!g_running) return 0; PyErr_SetNone(PyExc_KeyboardInterrupt); return -1; }
static void *watch(void *p)
{
    (void)p;
    const struct timespec t = {0, 100000000L};
    int asked = 0;
    while (g_running) {
        nanosleep(&t, NULL);
        if (g_cancel && *g_cancel && g_running && asked++ % 20 == 0) Py_AddPendingCall(interrupt, NULL);
    }
    return NULL;
}

static void say_status(PyStatus s)
{
    char b[400];
    snprintf(b, sizeof b, "Python could not start: %s: %s", s.func ? s.func : "?", s.err_msg ? s.err_msg : "?");
    if (g_line) g_line(g_user, b);
    if (PyThreadState_GetUnchecked() && PyErr_Occurred()) {     /* why, for the log */
        PyObject *e = PyErr_GetRaisedException(), *t = PyObject_Repr(e);
        const char *u = t ? PyUnicode_AsUTF8(t) : NULL;
        if (u && g_line) g_line(g_user, u);
        PyErr_Clear();
        if (e) { PyErr_SetRaisedException(e); PyErr_Print(); }
        Py_XDECREF(t);
    }
}

/* What the system answers for one file, step by step: written when Python cannot start. */
static void probe(const char *root)
{
    char p[600], b[800], first[4] = {0};
    struct stat st;
    snprintf(p, sizeof p, "%s/python314.zip", root);
    errno = 0; int r1 = stat(p, &st), e1 = errno;
    errno = 0; int f = open(p, O_RDONLY | O_CLOEXEC), e2 = errno;
    errno = 0; int g = f < 0 ? -9 : fcntl(f, F_GETFD), e3 = errno;
    errno = 0; int c = f < 0 ? -9 : ioctl(f, FIOCLEX, NULL), e4 = errno;
    errno = 0; long l = f < 0 ? -9 : (long)lseek(f, -22, SEEK_END), e5 = errno;
    errno = 0; long n = f < 0 ? -9 : (long)read(f, first, 4), e6 = errno;
    struct stat s2; memset(&s2, 0, sizeof s2);
    errno = 0; int r7 = f < 0 ? -9 : fstat(f, &s2), e7 = errno;
    if (f >= 0) close(f);
    snprintf(b, sizeof b, "probe: stat %d/%d mode %o size %lld; open %d/%d; getfd %d/%d; cloexec %d/%d; seek %ld/%ld; read %ld/%ld %02x%02x%02x%02x; fstat %d/%d mode %o block %ld; wchar %d",
             r1, e1, (unsigned)st.st_mode, (long long)st.st_size, f, e2, g, e3, c, e4, l, (long)e5, n, (long)e6, first[0] & 255, first[1] & 255, first[2] & 255, first[3] & 255, r7, e7, (unsigned)s2.st_mode, (long)s2.st_blksize, (int)sizeof(wchar_t));
    if (g_line) g_line(g_user, b);
}

static PyStatus add_path(PyConfig *c, const char *root, const char *rest)
{
    char p[600];
    snprintf(p, sizeof p, "%s%s", root, rest);
    wchar_t *w = Py_DecodeLocale(p, NULL);
    if (!w) return PyStatus_NoMemory();
    PyStatus s = PyWideStringList_Append(&c->module_search_paths, w);
    PyMem_RawFree(w);
    return s;
}

int py_run(const char *root, const char *script, int argc, const char *const *argv, void (*line)(void *, const char *), void *user, const volatile int *cancel)
{
    static int named;
    int status = 1;
    g_line = line; g_user = user; g_cancel = cancel; g_used = 0; g_made = 0;
    if (!named++) PyImport_AppendInittab("_ps5host", init_host);
    PyPreConfig pre;
    PyPreConfig_InitIsolatedConfig(&pre);
    pre.utf8_mode = 1;
    PyStatus s = Py_PreInitialize(&pre);
    if (PyStatus_Exception(s)) { say_status(s); return 1; }
    PyConfig c;
    PyConfig_InitIsolatedConfig(&c);
    c.site_import = 0; c.write_bytecode = 0; c.install_signal_handlers = 0; c.pathconfig_warnings = 0; c.use_environment = 0; c.buffered_stdio = 0;
    c.module_search_paths_set = 1;
    static const char *const places[] = {"/python314.zip", "/lib", "/python", "/extractor", "/tools", "/lib-dynload"};
    for (unsigned i = 0; i < sizeof places / sizeof places[0] && !PyStatus_Exception(s); i++) s = add_path(&c, root, places[i]);
    if (!PyStatus_Exception(s)) s = PyConfig_SetBytesString(&c, &c.program_name, "python3");
    if (!PyStatus_Exception(s)) s = PyConfig_SetBytesString(&c, &c.home, root);
    /* a place below the app's own folder: looked for at the top of the disk, the console answers EINVAL */
    char exe[600];
    snprintf(exe, sizeof exe, "%s/python3", root);
    if (!PyStatus_Exception(s)) s = PyConfig_SetBytesString(&c, &c.executable, exe);
    if (!PyStatus_Exception(s)) s = PyConfig_SetBytesString(&c, &c.base_executable, exe);
    if (!PyStatus_Exception(s)) s = Py_InitializeFromConfig(&c);
    PyConfig_Clear(&c);
    if (PyStatus_Exception(s)) { say_status(s); probe(root); return 1; }

    pthread_t w;
    g_running = 1;
    const int watching = pthread_create(&w, NULL, watch, NULL) == 0;
    PyObject *m = PyImport_ImportModule("ps5_run"), *args = PyList_New(0), *r = NULL;
    for (int i = 0; args && i < argc; i++) {
        PyObject *a = PyUnicode_DecodeFSDefault(argv[i]);
        if (a) { PyList_Append(args, a); Py_DECREF(a); }
    }
    if (m && args) r = PyObject_CallMethod(m, "run", "ssO", root, script, args);
    if (r) status = (int)PyLong_AsLong(r);
    else if (PyErr_ExceptionMatches(PyExc_KeyboardInterrupt)) { PyErr_Clear(); status = 130; }
    else {
        PyObject *e = PyErr_GetRaisedException(), *t = e ? PyObject_Repr(e) : NULL;
        const char *u = t ? PyUnicode_AsUTF8(t) : NULL;
        char b[600];
        snprintf(b, sizeof b, "Python: %s", u ? u : "unknown error");
        if (g_line) g_line(g_user, b);
        Py_XDECREF(t); Py_XDECREF(e); PyErr_Clear();
    }
    g_running = 0;
    Py_XDECREF(r); Py_XDECREF(args); Py_XDECREF(m);
    Py_BEGIN_ALLOW_THREADS
    if (watching) pthread_join(w, NULL);
    Py_END_ALLOW_THREADS
    PyErr_Clear();
    if (Py_FinalizeEx() < 0 && g_line) g_line(g_user, "Python did not end cleanly");
    if (g_used) end_line();
    if (cancel && *cancel) status = 130;
    return status;
}
