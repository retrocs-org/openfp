/* SPDX-License-Identifier: MIT */
#include <SDL.h>
#include <stdlib.h>
#include <string.h>
#include "platform/sdl2/map_publish.h"
#include "common/map_origin.h"
#include "platform/sdl2/maps.h"
#include "common/cloud.h"
#include "common/http.h"
typedef struct {SDL_Thread *thread;SDL_atomic_t done,cancelled;int legacy,has_key;char url[400],path[1024],session[65],*body,*text,reply[512];uint8_t key[32];int status;} Publication;
static Publication *job;
int map_publish_busy(void){return job!=NULL;}
static int cancelled(void *ctx){return SDL_AtomicGet(&((Publication *)ctx)->cancelled);}
static int publish_worker(void *ctx){Publication *j=ctx;j->status=http_request_cancel(j->url,j->body,j->reply,sizeof j->reply,15000,cancelled,j);SDL_AtomicSet(&j->done,1);return 0;}
static void release(void){if(job){SDL_WaitThread(job->thread,NULL);memset(job->session,0,sizeof job->session);if(job->body){memset(job->body,0,strlen(job->body));free(job->body);}free(job->text);free(job);job=NULL;}}
void map_publish_cancel(void){if(job)SDL_AtomicSet(&job->cancelled,1);}
void map_publish_shutdown(void){map_publish_cancel();release();}
int map_publish_start(const char *path,const uint8_t key[32],const char *listing,const char *author,int new_copy,char message[96]){
    if(job){snprintf(message,96,"PUBLICATION IN PROGRESS - ESC CANCELS");return -1;}
    Publication *j=calloc(1,sizeof *j);if(!j){snprintf(message,96,"NO MEMORY FOR PUBLICATION");return -1;}
    j->legacy=!cloud_copy_session(key,j->session);j->has_key=key!=NULL;
    if(!j->legacy&&strcmp(listing,"https://openfp.retrocs.org/api/")){memset(j,0,sizeof *j);free(j);snprintf(message,96,"USE THE OFFICIAL GALLERY FOR CLOUD PUBLICATION");return -1;}
    snprintf(j->url,sizeof j->url,"%s",j->legacy?listing:CLOUD_API);
    j->text=maps_read(path);if(!j->text){memset(j,0,sizeof *j);free(j);snprintf(message,96,"SAVE THE MAP BEFORE PUBLISHING");return -1;}
    MapOrigin origin;int revision=!j->legacy&&!new_copy&&map_origin_read(path,&origin)&&!strcmp(origin.service,"https://openfp.retrocs.org/api/");char number[24];size_t cap=0;
    int failed=http_form_grow(&j->body,&cap,"action",j->legacy?"map_upload":"map_publish")||http_form_grow(&j->body,&cap,"map",j->text);
    if(j->legacy)failed|=http_form_grow(&j->body,&cap,"author",author?author:"Player");else failed|=http_form_grow(&j->body,&cap,"session",j->session);
    snprintf(number,sizeof number,"%d",revision?origin.series:0);failed|=http_form_grow(&j->body,&cap,"series",number);
    snprintf(number,sizeof number,"%d",revision?origin.id:0);failed|=http_form_grow(&j->body,&cap,"expected",number);
    snprintf(j->path,sizeof j->path,"%s",path);if(key)memcpy(j->key,key,32);
    if(!failed)j->thread=SDL_CreateThread(publish_worker,"publish-map",j);
    if(!j->thread){free(j->text);if(j->body)memset(j->body,0,strlen(j->body));free(j->body);memset(j,0,sizeof *j);free(j);snprintf(message,96,"CANNOT START PUBLICATION");return -1;}
    job=j;snprintf(message,96,j->legacy?"SHARING ANONYMOUSLY - ESC CANCELS":revision?"PUBLISHING REVISION - ESC CANCELS":"PUBLISHING MAP - ESC CANCELS");return 0;
}
int map_publish_poll(const char *path,const uint8_t key[32],char message[96]){
    if(!job||!SDL_AtomicGet(&job->done))return 0;
    Publication *j=job;int current=!cancelled(j)&&((!key&&!j->has_key)||(key&&j->has_key&&!memcmp(key,j->key,32)))&&(j->legacy||cloud_has_account(key))&&!strcmp(path,j->path);
    if(current){
        char *text=maps_read(path);int unchanged=text&&!strcmp(text,j->text);free(text);
        if(j->status==200&&j->legacy)snprintf(message,96,"SHARED AS AN UNVERIFIED GALLERY MAP");
        else if(j->status==200){MapOrigin origin={0};char value[24];
            if(cloud_field(j->reply,"id",value,sizeof value))origin.id=atoi(value);
            if(cloud_field(j->reply,"series",value,sizeof value))origin.series=atoi(value);
            if(cloud_field(j->reply,"revision",value,sizeof value))origin.revision=atoi(value);
            snprintf(origin.service,sizeof origin.service,"https://openfp.retrocs.org/api/");
            if(origin.id<1||origin.series<1||origin.revision<1)snprintf(message,96,"INVALID PUBLICATION REPLY - CHECK YOUR MAPS ON WEB");
            else if(!unchanged||map_origin_write(path,&origin))snprintf(message,96,"PUBLISHED; TRACKING NOT SAVED - CHECK YOUR MAPS ON WEB");
            else snprintf(message,96,"PUBLISHED REVISION %d - SEE YOUR MAPS ON WEB",origin.revision);
        }else if(!cloud_field(j->reply,"error",message,96))snprintf(message,96,"PUBLICATION NOT CONFIRMED - CHECK YOUR MAPS ON WEB");
    }
    release();return current;
}
