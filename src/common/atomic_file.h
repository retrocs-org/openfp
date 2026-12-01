/* SPDX-License-Identifier: MIT */
#ifndef OFP_ATOMIC_FILE_H
#define OFP_ATOMIC_FILE_H
#include <stdio.h>
/* Private same-directory temporary file. Commit checks writes and preserves the
 * previous complete file as .bak. On failure the original remains untouched. */
typedef struct { FILE *stream; char path[1200], temporary[1240]; } AtomicFile;
FILE *atomic_file_open(AtomicFile *file, const char *path);
int atomic_file_commit(AtomicFile *file);
void atomic_file_abort(AtomicFile *file);
#endif
