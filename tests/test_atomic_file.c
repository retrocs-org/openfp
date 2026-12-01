/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "common/atomic_file.h"
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#define MKDIR(p) _mkdir(p)
#define RMDIR(p) _rmdir(p)
#else
#include <unistd.h>
#define MKDIR(p) mkdir(p,0700)
#define RMDIR(p) rmdir(p)
#endif
static void expect(const char *path,const char *text){char buf[100]={0};FILE *f=fopen(path,"rb");assert(f);fread(buf,1,sizeof buf-1,f);assert(!fclose(f));assert(!strcmp(buf,text));}
int main(void) {
    AtomicFile a;FILE *f;struct stat st;
    remove(TEST_DIR "/settings");remove(TEST_DIR "/settings.bak");RMDIR(TEST_DIR "/settings.bak");
    f=atomic_file_open(&a,TEST_DIR "/settings");assert(f);fputs("known good",f);assert(!atomic_file_commit(&a));
    assert(!stat(TEST_DIR "/settings",&st));
#ifndef _WIN32
    assert((st.st_mode&0777)==0600);
#endif
    f=atomic_file_open(&a,TEST_DIR "/settings");assert(f);fputs("incomplete",f);atomic_file_abort(&a);expect(TEST_DIR "/settings","known good");
    assert(!MKDIR(TEST_DIR "/settings.bak"));f=atomic_file_open(&a,TEST_DIR "/settings");assert(f);fputs("must not replace",f);assert(atomic_file_commit(&a));expect(TEST_DIR "/settings","known good");assert(!RMDIR(TEST_DIR "/settings.bak"));
#if defined(__linux__)
    f=atomic_file_open(&a,TEST_DIR "/settings");assert(f);a.stream=freopen("/dev/full","wb",f);assert(a.stream);fputs("disk full",a.stream);assert(atomic_file_commit(&a));expect(TEST_DIR "/settings","known good");
#endif
    f=atomic_file_open(&a,TEST_DIR "/settings");assert(f);fputs("write error",f);
#ifdef _WIN32
    assert(!_close(_fileno(f)));
#else
    assert(!close(fileno(f)));
#endif
    assert(atomic_file_commit(&a));expect(TEST_DIR "/settings","known good");
    f=atomic_file_open(&a,TEST_DIR "/settings");assert(f);fputs("complete replacement",f);assert(!atomic_file_commit(&a));expect(TEST_DIR "/settings","complete replacement");expect(TEST_DIR "/settings.bak","known good");
    remove(TEST_DIR "/settings");remove(TEST_DIR "/settings.bak");puts("Atomic saves: abort, failed backup and successful replacement preserve complete files");return 0;
}
