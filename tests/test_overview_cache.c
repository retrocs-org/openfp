/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <string.h>
#include "platform/sdl2/render.c"
static Game game;
static Uint32 output[128][128],previous[128][128];
static void read_pixels(SDL_Renderer *r){assert(!SDL_RenderReadPixels(r,NULL,SDL_PIXELFORMAT_ARGB8888,output,sizeof output[0]));}
int main(void) {
    SDL_Rect view={0,0,128,128};SDL_Surface *surface;SDL_Renderer *r;unsigned uploads;Uint64 start,warm,cold;
    assert(!SDL_Init(0));surface=SDL_CreateRGBSurfaceWithFormat(0,128,128,32,SDL_PIXELFORMAT_ARGB8888);assert(surface);r=SDL_CreateSoftwareRenderer(surface);assert(r);assert(!render_init(r));
    game.map.w=game.map.h=64;game.extras=EXTRA_NOFLAGS;game.biome=BIOME_DESERT;
    for(int y=0;y<64;y++)for(int x=0;x<64;x++)game.map.type[y][x]=(uint8_t)((x+y)%TILE_COUNT);
    render_overview(r,&game,&view,0);read_pixels(r);memcpy(previous,output,sizeof output);uploads=overview.uploads;
    render_overview(r,&game,&view,1);read_pixels(r);assert(uploads==overview.uploads&&!memcmp(output,previous,sizeof output));
    game.num_tanks=1;game.tanks[0].active=1;game.tanks[0].x=FX(32*TILE_SIZE);game.tanks[0].y=FX(32*TILE_SIZE);
    render_overview(r,&game,&view,2);read_pixels(r);assert(uploads==overview.uploads&&memcmp(output,previous,sizeof output));game.num_tanks=0;
    game.map.type[5][7]=TILE_WATER;render_overview(r,&game,&view,3);read_pixels(r);assert(overview.uploads==uploads+1&&output[10][14]==radar_color(TILE_WATER));
    render_map_preview(r,&game,&view,4);read_pixels(r);assert(output[10][14]==map_color(TILE_WATER,game.biome));
    game.biome=BIOME_MOON;render_map_preview(r,&game,&view,5);read_pixels(r);assert(output[10][14]==map_color(TILE_WATER,game.biome));
    game.map.w=32;game.map.h=48;render_overview(r,&game,&view,6);assert(overview.w==32&&overview.h==48);
    game.map.w=game.map.h=64;render_overview(r,&game,&view,0);uploads=overview.uploads;
    start=SDL_GetPerformanceCounter();for(int i=0;i<2000;i++)render_overview(r,&game,&view,0);warm=SDL_GetPerformanceCounter()-start;assert(overview.uploads==uploads);
    start=SDL_GetPerformanceCounter();for(int i=0;i<2000;i++){overview.valid=0;render_overview(r,&game,&view,0);}cold=SDL_GetPerformanceCounter()-start;
    printf("Overview software renderer, 64x64, 2000 frames: cached %.2f ms; forced rebuild %.2f ms; zero warm terrain uploads\n",warm*1000.0/SDL_GetPerformanceFrequency(),cold*1000.0/SDL_GetPerformanceFrequency());
    render_shutdown();assert(!overview.texture&&!overview.valid);SDL_DestroyRenderer(r);
    r=SDL_CreateSoftwareRenderer(surface);assert(r);assert(!render_init(r));render_overview(r,&game,&view,0);assert(overview.uploads==1);render_shutdown();SDL_DestroyRenderer(r);SDL_FreeSurface(surface);SDL_Quit();return 0;
}
