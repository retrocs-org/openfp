/* SPDX-License-Identifier: MIT */
#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif
#include "common/atomic_file.h"
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#include <share.h>
#else
#include <unistd.h>
#include <fcntl.h>
#endif
static FILE *temporary(char *name, size_t cap, const char *path) {
    int fd;
    if (snprintf(name,cap,"%s.tmp-XXXXXX",path)>=(int)cap) return NULL;
#ifdef _WIN32
    if (_mktemp_s(name,cap) || _sopen_s(&fd,name,_O_CREAT|_O_EXCL|_O_RDWR|_O_BINARY,_SH_DENYRW,_S_IREAD|_S_IWRITE)) return NULL;
    FILE *f=_fdopen(fd,"wb"); if(!f){_close(fd);remove(name);} return f;
#else
    fd=mkstemp(name); if(fd<0)return NULL;
    FILE *f=fdopen(fd,"wb"); if(!f){close(fd);remove(name);} return f;
#endif
}
static int finish(FILE *f) {
    int failed=ferror(f)!=0;
    if(fflush(f)) failed=1;
#ifdef _WIN32
    if(!failed && _commit(_fileno(f))) failed=1;
#else
    if(!failed && fsync(fileno(f))) failed=1;
#endif
    if(fclose(f))failed=1;
    return failed?-1:0;
}
static int replace(const char *from,const char *to) {
#ifdef _WIN32
    return MoveFileExA(from,to,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)?0:-1;
#else
    return rename(from,to);
#endif
}
FILE *atomic_file_open(AtomicFile *a,const char *path) {
    memset(a,0,sizeof *a);
    if(snprintf(a->path,sizeof a->path,"%s",path)>=(int)sizeof a->path)return NULL;
    a->stream=temporary(a->temporary,sizeof a->temporary,path);return a->stream;
}
void atomic_file_abort(AtomicFile *a) {
    if(a->stream)fclose(a->stream);
    a->stream=NULL;if(a->temporary[0])remove(a->temporary);a->temporary[0]=0;
}
int atomic_file_commit(AtomicFile *a) {
    char backup[1240],temp[1280],buf[4096]; FILE *old,*copy; size_t n; int ok;
    if(!a->stream)return -1;
    ok=finish(a->stream);a->stream=NULL;
    if(ok)goto fail;
    errno=0;old=fopen(a->path,"rb");
    if(old) {
        if(snprintf(backup,sizeof backup,"%s.bak",a->path)>=(int)sizeof backup){fclose(old);goto fail;}
        copy=temporary(temp,sizeof temp,backup);if(!copy){fclose(old);goto fail;}
        ok=1;while((n=fread(buf,1,sizeof buf,old))!=0)if(fwrite(buf,1,n,copy)!=n){ok=0;break;}
        if(ferror(old))ok=0;
        if(fclose(old))ok=0;
        if(finish(copy))ok=0;
        if(!ok || replace(temp,backup)){remove(temp);goto fail;}
    } else if(errno!=ENOENT)goto fail;
    if(replace(a->temporary,a->path))goto fail;
    a->temporary[0]=0;return 0;
fail: atomic_file_abort(a);return -1;
}
