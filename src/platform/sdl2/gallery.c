/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform/sdl2/gallery.h"
#include "platform/sdl2/input.h"
#include "platform/sdl2/maps.h"
#include "platform/sdl2/render.h"
#include "platform/sdl2/ui.h"
#include "common/http.h"
#include "common/map_origin.h"
#include <dirent.h>
#include "core/game.h"

static const char *const worlds[] = {"", "classic", "moon", "winter", "desert", "jungle", "swamp", "volcanic", "wasteland"};
static const char *const modes[] = {"", "classic", "flag", "conquest", "hardpoint", "deathmatch", "killconfirmed", "annihilation", "warlord"};
int gallery_favorite(const Gallery *g, int id) {
    for (int i=0; i<g->nfavs; i++) if (g->favs[i]==id) return 1;
    return 0;
}
void gallery_restore(Gallery *g, const Settings *settings) {
    g->world_filter=settings->gallery_world; g->mode_filter=settings->gallery_mode;
    if (g->world_filter<0 || g->world_filter>8) g->world_filter=0;
    if (g->mode_filter<0 || g->mode_filter>8) g->mode_filter=0;
    g->favorites_only=settings->gallery_favorites;
    g->nfavs=0;
    for (int i=0; !strcmp(settings->gallery_listing,settings->listing) && i<settings->n_gallery_favs && i<64; i++)
        if (settings->gallery_favs[i]>0 && !gallery_favorite(g,settings->gallery_favs[i])) g->favs[g->nfavs++]=settings->gallery_favs[i];
    snprintf(g->search,sizeof g->search,"%s",settings->gallery_search);
}
void gallery_store(const Gallery *g, Settings *settings) {
    snprintf(settings->gallery_listing,sizeof settings->gallery_listing,"%s",settings->listing);
    settings->gallery_world=g->world_filter;settings->gallery_mode=g->mode_filter;
    settings->gallery_favorites=g->favorites_only;settings->n_gallery_favs=g->nfavs;
    memcpy(settings->gallery_favs,g->favs,sizeof g->favs);
    snprintf(settings->gallery_search,sizeof settings->gallery_search,"%s",g->search);
}

static char ofp_gallery_service[256];
static Game preview; /* Parsed only on the menu thread: core scratch state is shared. */
enum { FETCH_LIST, FETCH_PREVIEW, FETCH_DOWNLOAD };
typedef struct {int series,revision;} LocalOrigin;
typedef struct {
    SDL_Thread *thread; SDL_atomic_t done, cancelled;
    int kind, status; GalleryEntry entry; char url[2400], directory[1100], service[256], *body;
    LocalOrigin local[2048];int nlocal;
} GalleryRequest;
static GalleryRequest *active, *queued;
static void release_job(GalleryRequest *j) { if (j) { free(j->body); free(j); } }
static int transfer_cancelled(void *ctx) { return SDL_AtomicGet((SDL_atomic_t *)ctx); }
static int worker(void *arg)
{
    GalleryRequest *j = arg;
    j->status = http_request_cancel(j->url, NULL, j->body, 210000, j->kind == FETCH_DOWNLOAD ? 8000 : 6000,transfer_cancelled,&j->cancelled);
    if(j->kind==FETCH_LIST&&j->status==200){
        DIR *dir=opendir(j->directory);struct dirent *de;unsigned scanned=0;
        if(dir){while(!SDL_AtomicGet(&j->cancelled)&&j->nlocal<2048&&scanned++<10000&&(de=readdir(dir))){
            size_t len=strlen(de->d_name);if(len<7||strcmp(de->d_name+len-7,".origin"))continue;
            char path[1400];MapOrigin origin;snprintf(path,sizeof path,"%s%.*s",j->directory,(int)(len-7),de->d_name);
            if(map_origin_read(path,&origin)&&!strcmp(origin.service,j->service))j->local[j->nlocal++]=(LocalOrigin){origin.series,origin.revision};
        }closedir(dir);}
    }
    SDL_AtomicSet(&j->done, 1); return 0;
}
static int launch(GalleryRequest *j)
{
    j->thread = SDL_CreateThread(worker, "map-gallery", j);
    if (!j->thread) return -1;
    active = j; return 0;
}
static int start(Gallery *g, const char *listing, int kind)
{
    GalleryRequest *j = calloc(1, sizeof *j); char query[1800];
    if (!j || !(j->body = calloc(1, 210000))) { release_job(j); snprintf(g->status,sizeof g->status,"NO MEMORY FOR MAP REQUEST"); return -1; }
    j->kind = kind;snprintf(j->directory,sizeof j->directory,"%s",maps_user_dir());snprintf(j->service,sizeof j->service,"%s",listing);
    if (kind == FETCH_LIST) {
        char number[32], ids[800]="";
        snprintf(query,sizeof query,"action=maps&format=text&paged=1&details=1&limit=120&offset=%d",g->page*120);
        http_form(query,sizeof query,"world",worlds[g->world_filter]);
        http_form(query,sizeof query,"mode",modes[g->mode_filter]);
        http_form(query,sizeof query,"q",g->search);
        if(g->favorites_only) {
            for(int i=0;i<g->nfavs;i++) {
                snprintf(number,sizeof number,"%s%d",i?",":"",g->favs[i]);
                strncat(ids,number,sizeof ids-strlen(ids)-1);
            }
            http_form(query,sizeof query,"ids",ids);
        }
    }
    else { j->entry = g->e[g->sel]; snprintf(query,sizeof query,"action=map&id=%d%s",j->entry.id,kind==FETCH_DOWNLOAD?"&download=1":""); }
    snprintf(j->url,sizeof j->url,"%.400s%s%s",listing,strchr(listing,'?')?"&":"?",query);
    http_init();
    if (active) { SDL_AtomicSet(&active->cancelled,1); release_job(queued); queued=j; }
    else if (launch(j)) { release_job(j); snprintf(g->status,sizeof g->status,"CANNOT START MAP REQUEST"); return -1; }
    g->loading=1;g->downloading=kind==FETCH_DOWNLOAD;g->list_loading=kind==FETCH_LIST;
    snprintf(g->status,sizeof g->status,kind==FETCH_LIST?"FETCHING MAPS... ESC: CANCEL":kind==FETCH_DOWNLOAD?"DOWNLOADING... ESC: CANCEL":"LOADING PREVIEW... ESC: CANCEL");
    return 0;
}
void gallery_cancel(Gallery *g)
{
    if(active)SDL_AtomicSet(&active->cancelled,1);
    release_job(queued);queued=NULL;g->loading=g->downloading=g->list_loading=0;
    g->requested=g->n?g->e[g->sel].id:0;
    snprintf(g->status,sizeof g->status,"CANCELLED - R: RETRY");
}
void gallery_shutdown(void)
{
    release_job(queued);queued=NULL;
    if(active){SDL_AtomicSet(&active->cancelled,1);SDL_WaitThread(active->thread,NULL);release_job(active);active=NULL;}
}
static int fetch_page(Gallery *g,const char *listing)
{
    if (g->favorites_only && !g->nfavs) {
        gallery_cancel(g);g->n=0;g->fetched=1;g->has_more=0;
        snprintf(g->status,sizeof g->status,"NO FAVOURITES YET");return 0;
    }
    g->n=g->sel=g->top=g->fetched=0;g->shown=-1;g->requested=0;g->preview_failed=0;g->has_more=0;
    return start(g,listing,FETCH_LIST);
}
int gallery_fetch(Gallery *g,const char *listing) { snprintf(ofp_gallery_service,sizeof ofp_gallery_service,"%s",listing);g->page=0;return fetch_page(g,listing); }
void gallery_search(Gallery *g,const char *listing,const char *search) {
    unsigned n=0;
    for(;*search && n+1<sizeof g->search;search++) if((unsigned char)*search>=32 && *search!=127)g->search[n++]=*search;
    g->search[n]=0;gallery_fetch(g,listing);
}
static void parse_list(Gallery *g,char *body,const GalleryRequest *request)
{
    char *line,*next;g->n=0;g->fetched=1;g->paged=0;g->has_more=0;
    for(line=body;*line&&g->n<120;line=next){
        char *f[13],*p=line,*end;int k;GalleryEntry *e=&g->e[g->n];long id;
        next=strchr(line,'\n');if(next)*next++=0;else next=line+strlen(line);
        if(!strncmp(line,"# OFP_GALLERY 2\t",16)) {g->paged=1;g->has_more=line[16]=='1';continue;}
        for(k=0;k<13;k++){f[k]=p;p=strchr(p,'\t');if(!p){k++;break;}*p++=0;}
        if(k<7)continue;
        id=strtol(f[0],&end,10);if(*end || id<1 || id>2147483647)continue;
        memset(e,0,sizeof *e);e->id=(int)id;e->size=atoi(f[5]);e->downloads=atoi(f[6]);
        snprintf(e->name,sizeof e->name,"%.47s",f[1]);snprintf(e->author,sizeof e->author,"%.19s",f[2]);
        snprintf(e->world,sizeof e->world,"%.15s",f[3]);snprintf(e->time,sizeof e->time,"%.7s",f[4]);
        if(k>=8)snprintf(e->modes,sizeof e->modes,"%.99s",f[7]);
        if(k>=12){e->latest_revision=k>=13?atoi(f[12]):0;e->series=atoi(f[8]);e->revision=atoi(f[9]);e->latest=atoi(f[10]);e->verified=atoi(f[11])==1;e->update=e->latest>0&&e->latest!=e->id;}
        int local_revision=0;for(int i=0;i<request->nlocal;i++)if(request->local[i].series==e->series&&request->local[i].revision>local_revision)local_revision=request->local[i].revision;
        if(local_revision&&local_revision<e->revision)e->update=1;
        g->n++;
    }
    if(!g->paged && (g->page || g->world_filter || g->mode_filter || g->search[0] || g->favorites_only)) {
        g->n=0;snprintf(g->status,sizeof g->status,"UPDATE WEBSITE FOR GALLERY FILTERS");
    }else snprintf(g->status,sizeof g->status,g->n?"PAGE %d: %d MAPS%s":"NO MATCHING MAPS",g->page+1,g->n,g->has_more?" + MORE":"");
}
static int save_map(Gallery *g,const GalleryEntry *e,const char *body)
{
    char slug[48],base[1100],temporary[1150];int i,n=0,suffix;FILE *f;
    for(i=0;e->name[i]&&n<40;i++){
        unsigned char c=(unsigned char)e->name[i];
        if(c>='A'&&c<='Z')c+=32;
        if((c>='a'&&c<='z')||(c>='0'&&c<='9'))slug[n++]=(char)c;
        else if(n&&slug[n-1]!='-')slug[n++]='-';
    }
    while(n&&slug[n-1]=='-')n--;
    slug[n]=0;
    snprintf(base,sizeof base,"%sgallery-%d-%s",maps_user_dir(),e->id,n?slug:"map");
    for(suffix=0;suffix<1000;suffix++){
        if(suffix)snprintf(g->saved_path,sizeof g->saved_path,"%.1050s-%d.ofpmap",base,suffix);
        else snprintf(g->saved_path,sizeof g->saved_path,"%.1050s.ofpmap",base);
        f=fopen(g->saved_path,"rb");if(!f)break;fclose(f);
    }
    if(suffix==1000)return -1;
    snprintf(temporary,sizeof temporary,"%s.part",g->saved_path);
    f=fopen(temporary,"wb");if(!f)return -1;
    i=fwrite(body,1,strlen(body),f)==strlen(body);if(fclose(f))i=0;
    if(!i||rename(temporary,g->saved_path)){remove(temporary);return -1;}
    if(e->series){MapOrigin origin={e->series,e->id,e->revision,""};snprintf(origin.service,sizeof origin.service,"%s",ofp_gallery_service);if(map_origin_write(g->saved_path,&origin)){snprintf(g->status,sizeof g->status,"MAP SAVED; REVISION TRACKING FAILED");return 0;}}
    snprintf(g->status,sizeof g->status,"SAVED: IT IS UNDER MAP NOW");return 0;
}
int gallery_poll(Gallery *g,const char *listing)
{
    int result=GAL_NOTHING;
    if(active&&SDL_AtomicGet(&active->done)){
        GalleryRequest *j=active;SDL_WaitThread(j->thread,NULL);
        if(!SDL_AtomicGet(&j->cancelled)&&!queued){
            g->loading=g->downloading=g->list_loading=0;
            if(j->status!=200){g->fetched=1;g->preview_failed=1;snprintf(g->status,sizeof g->status,"REQUEST FAILED - R: RETRY");}
            else if(j->kind==FETCH_LIST)parse_list(g,j->body,j);
            else if(g->n&&g->e[g->sel].id==j->entry.id){
                if(strncmp(j->body,"OFPMAP",6)||game_init_map(&preview,1,j->body)){
                    g->preview_failed=1;snprintf(g->status,sizeof g->status,"INVALID MAP - R: RETRY");
                }else if(j->kind==FETCH_DOWNLOAD){
                    if(save_map(g,&j->entry,j->body))snprintf(g->status,sizeof g->status,"CANNOT SAVE IN YOUR MAPS FOLDER");
                    else {result=GAL_SAVED;g->e[g->sel].update=0;}
                    g->shown=g->sel;
                }else{g->shown=g->sel;g->preview_failed=0;snprintf(g->status,sizeof g->status,"PAGE %d: %d MAPS%s",g->page+1,g->n,g->has_more?" + MORE":"");}
            }
        }
        release_job(j);active=NULL;
    }
    if(!active&&queued){GalleryRequest *j=queued;queued=NULL;if(launch(j)){release_job(j);g->loading=g->downloading=g->list_loading=0;snprintf(g->status,sizeof g->status,"CANNOT START MAP REQUEST");}}
    if(!g->loading&&g->n&&g->e[g->sel].id!=g->requested){
        g->requested=g->e[g->sel].id;start(g,listing,FETCH_PREVIEW);
    }
    return result;
}
int gallery_key(Gallery *g,SDL_Scancode key,const char *listing)
{
    if(key==SDL_SCANCODE_U&&g->n&&!g->loading&&g->e[g->sel].latest_revision>0&&g->e[g->sel].latest>0&&g->e[g->sel].latest!=g->e[g->sel].id){g->e[g->sel].id=g->e[g->sel].latest;g->e[g->sel].revision=g->e[g->sel].latest_revision;g->requested=g->e[g->sel].id;return start(g,listing,FETCH_DOWNLOAD)?GAL_NOTHING:GAL_CHANGED;}
    if(key==SDL_SCANCODE_ESCAPE){
        if(g->filters_open){g->filters_open=0;return GAL_NOTHING;}
        if(g->loading){gallery_cancel(g);return GAL_NOTHING;}return GAL_BACK;
    }
    if(g->downloading)return GAL_NOTHING;
    if(key==SDL_SCANCODE_TAB){g->filters_open=!g->filters_open;return GAL_NOTHING;}
    if(key==SDL_SCANCODE_SLASH){snprintf(g->search_draft,sizeof g->search_draft,"%s",g->search);return GAL_SEARCH;}
    if(g->filters_open){
        if(key==SDL_SCANCODE_UP)g->filter_row=(g->filter_row+3)%4;
        if(key==SDL_SCANCODE_DOWN)g->filter_row=(g->filter_row+1)%4;
        if(key==SDL_SCANCODE_LEFT||key==SDL_SCANCODE_RIGHT||key==SDL_SCANCODE_RETURN||key==SDL_SCANCODE_SPACE){
            int dir=key==SDL_SCANCODE_LEFT?-1:1;
            if(g->filter_row==3){snprintf(g->search_draft,sizeof g->search_draft,"%s",g->search);return GAL_SEARCH;}
            if(g->filter_row==0)g->world_filter=(g->world_filter+9+dir)%9;
            else if(g->filter_row==1)g->mode_filter=(g->mode_filter+9+dir)%9;
            else g->favorites_only=!g->favorites_only;
            gallery_fetch(g,listing);return GAL_CHANGED;
        }
        return GAL_NOTHING;
    }
    if(key==SDL_SCANCODE_R||key==SDL_SCANCODE_F5){fetch_page(g,listing);return GAL_NOTHING;}
    if(key==SDL_SCANCODE_PAGEUP&&g->page>0){g->page--;fetch_page(g,listing);return GAL_NOTHING;}
    if(key==SDL_SCANCODE_PAGEDOWN&&g->has_more){g->page++;fetch_page(g,listing);return GAL_NOTHING;}
    if(key==SDL_SCANCODE_F&&g->n&&!g->list_loading){
        int id=g->e[g->sel].id,i;
        for(i=0;i<g->nfavs&&g->favs[i]!=id;i++){}
        if(i<g->nfavs){memmove(g->favs+i,g->favs+i+1,(size_t)(g->nfavs-i-1)*sizeof g->favs[0]);g->nfavs--;}
        else if(g->nfavs<64)g->favs[g->nfavs++]=id;
        else{snprintf(g->status,sizeof g->status,"64 FAVOURITES: REMOVE ONE FIRST");return GAL_NOTHING;}
        if(g->favorites_only)gallery_fetch(g,listing);
        return GAL_CHANGED;
    }
    if(g->list_loading)return GAL_NOTHING;
    {int before=g->sel;
    if(key==SDL_SCANCODE_UP&&g->sel>0)g->sel--;
    if(key==SDL_SCANCODE_DOWN&&g->sel+1<g->n)g->sel++;
    if(g->sel!=before){g->requested=g->e[g->sel].id;start(g,listing,FETCH_PREVIEW);}}
    if((key==SDL_SCANCODE_RETURN||key==SDL_SCANCODE_SPACE||key==SDL_SCANCODE_KP_ENTER)&&g->n){
        g->requested=g->e[g->sel].id;start(g,listing,FETCH_DOWNLOAD);
    }
    return GAL_NOTHING;
}
static void gallery_text(SDL_Renderer *r,int x,int y,int width,Rgb color,const char *text)
{
    char copy[96];int chars=width/ui_text_width("M",1);
    if(chars<1)return;if(chars>95)chars=95;
    snprintf(copy,sizeof copy,"%.*s",chars,text);
    if((int)strlen(text)>chars && chars>3)memcpy(copy+chars-3,"...",3);
    for(char *p=copy;*p;p++)if(*p>='a'&&*p<='z')*p-=32;
    ui_text(r,x,y,1,color,copy);
}
void gallery_draw(SDL_Renderer *r, Gallery *g, const char *listing_url, int sw, int sh, uint32_t frame)
{
    const HudColors *c=ui_colors();char buf[160];int i,y,left=176,pad=input_pad_count() && input_active_device()>=DEV_PAD1;
    (void)listing_url;
    ui_backdrop(r,0,0,sw,sh);
    Rgb paper={22,22,18};
    ui_fill(r,6,6,sw-12,24,paper);ui_fill(r,6,32,sw-12,29,paper);
    ui_fill(r,6,64,left,123,paper);ui_fill(r,186,64,sw-192,123,paper);
    ui_fill(r,6,188,sw-12,24,paper);ui_frame(r,6,6,sw-12,24);
    ui_text_bold(r,12,9,1,c->value,"MAP GALLERY");
    gallery_text(r,12,20,sw-24,UI_GREY,g->status);
    for(i=0;i<3;i++) {
        int x=8+i*(sw-16)/3,w=(sw-16)/3-3;
        if(g->filters_open&&g->filter_row==i)ui_fill(r,x,34,w,12,c->value);
        if(i==0)snprintf(buf,sizeof buf,"WORLD: %s",g->world_filter?worlds[g->world_filter]:"ALL");
        else if(i==1)snprintf(buf,sizeof buf,"MODE: %s",g->mode_filter?modes[g->mode_filter]:"ALL");
        else snprintf(buf,sizeof buf,"FAVS: %s",g->favorites_only?"ONLY":"ALL");
        gallery_text(r,x+2,36,w-4,g->filters_open&&g->filter_row==i?(Rgb){20,18,10}:UI_WHITE,buf);
    }
    if(g->filters_open&&g->filter_row==3)ui_fill(r,8,49,sw-16,12,c->value);
    snprintf(buf,sizeof buf,"SEARCH [%s]: %s",pad?input_button_name(-1,SDL_CONTROLLER_BUTTON_START):"/",g->search[0]?g->search:"NAME OR AUTHOR");
    gallery_text(r,10,51,sw-20,g->filters_open&&g->filter_row==3?(Rgb){20,18,10}:UI_GREY,buf);
    ui_frame(r,6,64,left,123);ui_frame(r,186,64,sw-192,123);
    if(g->sel<g->top)g->top=g->sel;if(g->sel>=g->top+11)g->top=g->sel-10;
    for(i=g->top,y=69;i<g->n&&i<g->top+11;i++,y+=10) {
        int selected=i==g->sel;
        if(selected)ui_fill(r,8,y-1,left-4,10,c->value);
        snprintf(buf,sizeof buf,"%s%.24s",gallery_favorite(g,g->e[i].id)?"* ":"  ",g->e[i].name);
        gallery_text(r,10,y,left-8,selected?(Rgb){20,18,10}:UI_WHITE,buf);
    }
    if(g->n) {
        const GalleryEntry *e=&g->e[g->sel];SDL_Rect pic={192+(sw-204-108)/2,68,108,94};
        if(g->shown==g->sel)render_map_preview(r,&preview,&pic,frame);
        else gallery_text(r,196,108,sw-204,UI_GREY,g->loading?"LOADING...":"NO PREVIEW");
        if(e->revision)snprintf(buf,sizeof buf,"R%d %s%s",e->revision,e->verified?"CREATOR: ":"BY: ",e->author[0]?e->author:"UNKNOWN");
        else snprintf(buf,sizeof buf,"UNVERIFIED: %s",e->author[0]?e->author:"UNKNOWN");
        gallery_text(r,192,166,sw-204,UI_GREY,buf);gallery_text(r,192,176,sw-204,UI_GREY,e->update?"UPDATE AVAILABLE":e->modes);
    }
    if(pad)snprintf(buf,sizeof buf,"PAGE %d%s  LB/RB: PAGES  %s: FAV",g->page+1,g->has_more?" +":"",input_button_name(-1,SDL_CONTROLLER_BUTTON_X));
    else snprintf(buf,sizeof buf,"PAGE %d%s  PGUP/DN: PAGES  F: FAV",g->page+1,g->has_more?" +":"");
    gallery_text(r,10,190,sw-20,UI_GREY,buf);
    if(g->filters_open)snprintf(buf,sizeof buf,"ARROWS: FILTER  %s: CHANGE  %s: CLOSE",pad?input_select_name(-1):"ENTER",pad?input_back_name(-1):"ESC");
    else if(pad)snprintf(buf,sizeof buf,"%s: GET  %s: LATEST  %s: FILTER",input_select_name(-1),input_button_name(-1,SDL_CONTROLLER_BUTTON_RIGHTSTICK),input_button_name(-1,SDL_CONTROLLER_BUTTON_Y));
    else snprintf(buf,sizeof buf,"ENTER: GET  U: LATEST  TAB: FILTER");
    gallery_text(r,10,sh-14,sw-20,UI_GREY,buf);
}
