/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \
 * | || || ( ( | | |\ V ( ( | ( (_| | |_| |
 * |_||_||_||\_||_|_| \_/ \_||_|\____|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#include "malvado/palette.h"
#include <stdlib.h>
#include <stdint.h>

struct MvPalette { size_t size; uint32_t refs; MvColor colors[256]; };
MvResult mv_palette_create(const MvColor *colors,size_t n,MvPalette **out){
    if(!colors||!out||n<1||n>256)return MV_INVALID_ARGUMENT;
    MvPalette *p=malloc(sizeof(*p));if(!p)return MV_OUT_OF_MEMORY;
    p->size=n;p->refs=1;for(size_t i=0;i<n;i++)p->colors[i]=colors[i];*out=p;return MV_OK;
}
MvResult mv_palette_retain(MvPalette*p){if(!p)return MV_INVALID_ARGUMENT;if(p->refs==UINT32_MAX)return MV_OVERFLOW;p->refs++;return MV_OK;}
MvResult mv_palette_release(MvPalette*p){if(!p)return MV_INVALID_ARGUMENT;if(--p->refs==0)free(p);return MV_OK;}
MvResult mv_palette_size(const MvPalette*p,size_t*out){if(!p||!out)return MV_INVALID_ARGUMENT;*out=p->size;return MV_OK;}
MvResult mv_palette_get(const MvPalette*p,size_t i,MvColor*out){if(!p||!out)return MV_INVALID_ARGUMENT;if(i>=p->size)return MV_NOT_FOUND;*out=p->colors[i];return MV_OK;}
MvResult mv_palette_set(MvPalette*p,size_t i,MvColor c){if(!p)return MV_INVALID_ARGUMENT;if(i>=p->size)return MV_NOT_FOUND;p->colors[i]=c;return MV_OK;}
MvResult mv_palette_copy(const MvPalette*p,MvColor*out,size_t cap){if(!p||!out)return MV_INVALID_ARGUMENT;if(cap<p->size)return MV_BUFFER_TOO_SMALL;for(size_t i=0;i<p->size;i++)out[i]=p->colors[i];return MV_OK;}
MvResult mv_palette_clone(const MvPalette*p,MvPalette**out){if(!p||!out)return MV_INVALID_ARGUMENT;return mv_palette_create(p->colors,p->size,out);}
MvResult mv_palette_find(const MvPalette*p,MvColor c,size_t*out){if(!p||!out)return MV_INVALID_ARGUMENT;size_t best=0;uint32_t bd=UINT32_MAX;for(size_t i=0;i<p->size;i++){int dr=(int)c.r-p->colors[i].r,dg=(int)c.g-p->colors[i].g,db=(int)c.b-p->colors[i].b;uint32_t d=(uint32_t)(dr*dr+dg*dg+db*db);if(d<bd){bd=d;best=i;}}*out=best;return MV_OK;}
MvResult mv_palette_rotate(MvPalette*p,size_t first,size_t last,int64_t steps){
    if(!p||first>last||last>=p->size)return MV_INVALID_ARGUMENT;
    size_t n=last-first+1;if(n<2)return MV_OK;
    int64_t mod=(int64_t)n,shift=steps%mod;if(shift<0)shift+=mod;if(shift==0)return MV_OK;
    MvColor temp[256];for(size_t i=0;i<n;i++)temp[(i+(size_t)shift)%n]=p->colors[first+i];
    for(size_t i=0;i<n;i++)p->colors[first+i]=temp[i];return MV_OK;
}
