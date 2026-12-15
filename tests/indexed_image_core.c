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
