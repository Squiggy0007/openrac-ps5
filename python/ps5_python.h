/* Put before every C file of Python (build-python.sh). SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <pthread_np.h>
#include <stddef.h>
int getentropy(void *buffer, size_t length);    /* py_run.c: an app may not open /dev/urandom */
