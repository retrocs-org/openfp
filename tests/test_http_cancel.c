/* SPDX-License-Identifier: MIT */
#if defined(__linux__) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "common/http.h"
#include "common/net.h"
#ifdef OFP_TEST_PLAIN_RESOLVER
#include <netdb.h>
#include <sys/select.h>
#undef getaddrinfo
int getaddrinfo(const char *,const char *,const struct addrinfo *,struct addrinfo **);
int fixture_getaddrinfo(const char *host,const char *port,const struct addrinfo *hints,struct addrinfo **result) {
    if(!strcmp(host,"ofp-cancel.invalid")){struct timeval delay={1,0};select(0,NULL,NULL,NULL,&delay);*result=NULL;return EAI_AGAIN;}
    return getaddrinfo(host,port,hints,result);
}
#endif
static int stop(void *ctx){return net_ms()-*(uint32_t *)ctx>=100;}
static int immediate(void *ctx){(void)ctx;return 1;}
int main(int argc,char **argv){
    char url[256],out[128];uint32_t start;int rc;assert(argc==2);assert(!http_init());
#ifdef OFP_TEST_PLAIN_RESOLVER
    start=net_ms();rc=http_request_cancel("http://ofp-cancel.invalid/",NULL,out,sizeof out,10000,stop,&start);assert(rc==HTTP_CANCELLED&&!out[0]&&net_ms()-start<500);
#endif
    snprintf(url,sizeof url,"%s/slow",argv[1]);start=net_ms();strcpy(out,"old response");
    rc=http_request_cancel(url,NULL,out,sizeof out,10000,stop,&start);assert(rc==HTTP_CANCELLED&&!out[0]&&net_ms()-start<500);
    start=net_ms();rc=http_request_cancel(url,"password=fixture",out,sizeof out,10000,stop,&start);assert(rc==HTTP_CANCELLED&&!out[0]&&net_ms()-start<500);
    rc=http_request_cancel(url,NULL,out,sizeof out,10000,immediate,NULL);assert(rc==HTTP_CANCELLED&&!out[0]);
    snprintf(url,sizeof url,"%s/ok",argv[1]);assert(http_request(url,NULL,out,sizeof out,1000)==200&&!strcmp(out,"complete"));
    snprintf(url,sizeof url,"%s/overflow",argv[1]);assert(http_request(url,NULL,out,sizeof out,1000)==-1&&!out[0]);
#ifdef OFP_TEST_PLAIN_RESOLVER
    {struct timeval delay={1,100000};select(0,NULL,NULL,NULL,&delay);}
    snprintf(url,sizeof url,"%s/ok",argv[1]);assert(http_request(url,NULL,out,sizeof out,1000)==200&&!strcmp(out,"complete"));
#endif
    puts("HTTP: cancelled active GET/POST, cleared partial bodies, retry and overflow passed");return 0;
}
