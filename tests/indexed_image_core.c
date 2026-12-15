/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \
 * | || || ( ( | | |\ V ( ( | ( (_| | |_| |
 * |_||_||_||\_||_| \_/ \_||_|\____|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <string.h>
#include "indexed_image.h"

int main(void)
{
    const MvColor palette[]={{10,20,30,255},{40,50,60,90}};
    const uint8_t rgba[]={10,20,30,255, 201,202,203,0, 40,50,60,255};
    uint8_t index[3]={9,9,9}, mask[3]={9,9,9};
    char error[80];
    assert(malvado_indexed_rgba_map(rgba,3,palette,2,index,mask,error,sizeof(error),3)==MV_OK);
    assert(index[0]==0 && index[1]==0 && index[2]==1);
    assert(mask[0]==1 && mask[1]==0 && mask[2]==1);
    uint8_t expanded[sizeof(rgba)];
    malvado_indexed_rgba_expand(index,mask,3,palette,expanded);
    const uint8_t expected[]={10,20,30,255, 10,20,30,0, 40,50,60,90};
    assert(memcmp(expanded,expected,sizeof(expected))==0);
    MvColor alternate[]={{90,80,70,30},{60,50,40,0}};
    malvado_indexed_rgba_expand(index,mask,3,alternate,expanded);
    const uint8_t alternate_expected[]={90,80,70,30, 90,80,70,0, 60,50,40,0};
    assert(memcmp(expanded,alternate_expected,sizeof(alternate_expected))==0);
    MvColor full_palette[256];
    for (size_t i=0;i<256;++i) full_palette[i]=(MvColor){(uint8_t)i,0,0,255};
    const uint8_t last_index_pixel[]={255,0,0,255};
    assert(malvado_indexed_rgba_map(last_index_pixel,1,full_palette,256,index,mask,
        error,sizeof(error),1)==MV_OK);
    assert(index[0]==255 && mask[0]==1);
    uint8_t last_expanded[4];
    malvado_indexed_rgba_expand(index,mask,1,full_palette,last_expanded);
    const uint8_t expected_last[]={255,0,0,255};
    assert(memcmp(last_expanded,expected_last,sizeof(expected_last))==0);
    const uint8_t partial[]={10,20,30,127};
    assert(malvado_indexed_rgba_map(partial,1,palette,2,index,mask,error,sizeof(error),1)==MV_INVALID_ARGUMENT);
    assert(strstr(error,"partial alpha") && strstr(error,"(0,0)"));
    const uint8_t unmatched[]={0,0,0,255};
    assert(malvado_indexed_rgba_map(unmatched,1,palette,2,index,mask,error,sizeof(error),1)==MV_INVALID_ARGUMENT);
    assert(strstr(error,"unmapped RGB") && strstr(error,"(0,0)"));
    const MvColor duplicate[]={{1,2,3,255},{1,2,3,0}};
    assert(malvado_indexed_rgba_map(rgba,1,duplicate,2,index,mask,error,sizeof(error),1)==MV_INVALID_ARGUMENT);
    assert(strstr(error,"duplicate RGB"));
    return 0;
}
