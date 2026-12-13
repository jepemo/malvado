#include "malvado/color.h"
#include "malvado/palette.h"
#include <assert.h>
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#undef assert
#define assert(condition) do { if (!(condition)) abort(); } while (0)

static int same(MvColor a,MvColor b){return a.r==b.r&&a.g==b.g&&a.b==b.b&&a.a==b.a;}
int main(void){
    MvColor c={1,2,3,4}, before=c; char hex[9]="unchange";
    assert(mv_color_rgb(255,1,2,&c)==MV_OK&&same(c,(MvColor){255,1,2,255}));
    c=before;assert(mv_color_rgba(256,2,3,4,&c)==MV_INVALID_ARGUMENT&&same(c,before));
    assert(mv_color_from_hex("#12aBcF80",9,&c)==MV_OK&&same(c,(MvColor){18,171,207,128}));
    assert(mv_color_from_hex("#12\0BcF",7,&c)==MV_INVALID_ARGUMENT);
    assert(mv_color_from_hex("#12345g",7,&c)==MV_INVALID_ARGUMENT);
    assert(mv_color_to_hex((MvColor){18,171,207,128},hex,8)==MV_BUFFER_TOO_SMALL&&strcmp(hex,"unchange")==0);
    assert(mv_color_to_hex((MvColor){18,171,207,255},hex,8)==MV_OK&&strcmp(hex,"#12ABCF")==0);
    assert(mv_color_hsv(-720.0,1,1,8,&c)==MV_OK&&same(c,(MvColor){255,0,0,8}));
    assert(mv_color_hsv(DBL_MAX,1,1,255,&c)==MV_OK);
    assert(mv_color_hsv(INFINITY,1,1,255,&before)==MV_INVALID_ARGUMENT);
    assert(mv_color_hsl(210,1,.5,77,&c)==MV_OK&&same(c,(MvColor){0,128,255,77}));
    double h=-1,s=-1,l=-1;unsigned char a=0;
    assert(mv_color_to_hsl((MvColor){1,0,0,255},&h,&s,&l,&a)==MV_OK&&s<=1.0);
    assert(mv_color_to_hsl(c,&h,&s,&l,&a)==MV_OK&&fabs(h-209.88235294117646)<1e-9&&fabs(s-1)<1e-9&&fabs(l-.5)<1e-9&&a==77);
    assert(mv_color_to_hsv(c,&h,&h,&l,&a)==MV_INVALID_ARGUMENT);
    MvColor grey={64,64,64,9};double v;
    assert(mv_color_to_hsv(grey,&h,&s,&v,&a)==MV_OK&&h==0&&s==0&&v==64.0/255.0&&a==9);
    assert(mv_color_lerp((MvColor){0,0,0,0},(MvColor){1,3,5,255},.5,&c)==MV_OK&&same(c,(MvColor){1,2,3,128}));
    assert(mv_color_lighten((MvColor){0,0,0,7},.5,&c)==MV_OK&&same(c,(MvColor){128,128,128,7}));
    assert(mv_color_darken((MvColor){255,255,255,7},.5,&c)==MV_OK&&same(c,(MvColor){128,128,128,7}));
    assert(same(mv_color_grayscale((MvColor){255,0,0,41}),(MvColor){54,54,54,41}));
    assert(same(mv_color_grayscale((MvColor){0,14,76,41}),(MvColor){16,16,16,41}));
    assert(mv_color_with_alpha(before,12,&c)==MV_OK&&c.r==before.r&&c.a==12);
    assert(mv_color_with_alpha(before,256,&c)==MV_INVALID_ARGUMENT);

    MvColor colors[]={{0,0,0,0},{255,0,0,1},{0,255,0,2},{0,0,255,3}};
    MvPalette *p=NULL,*clone=NULL; MvColor copy[4]; size_t n=0,index=99;
    assert(mv_palette_create(colors,4,&p)==MV_OK);
    assert(mv_palette_create(colors,0,&clone)==MV_INVALID_ARGUMENT&&clone==NULL);
    assert(mv_palette_size(p,&n)==MV_OK&&n==4);
    copy[0]=(MvColor){8,8,8,8};assert(mv_palette_copy(p,copy,3)==MV_BUFFER_TOO_SMALL&&copy[0].r==8);
    assert(mv_palette_copy(p,copy,4)==MV_OK&&same(copy[3],colors[3]));
    before=c;assert(mv_palette_get(p,4,&c)==MV_NOT_FOUND&&same(c,before));
    assert(mv_palette_set(p,1,(MvColor){250,0,0,90})==MV_OK);
    assert(mv_palette_find(p,(MvColor){254,0,0,255},&index)==MV_OK&&index==1);
    MvColor tied[]={{0,0,0,0},{2,0,0,255}};MvPalette *ties=NULL;
    assert(mv_palette_create(tied,2,&ties)==MV_OK);
    assert(mv_palette_find(ties,(MvColor){1,0,0,77},&index)==MV_OK&&index==0);
    assert(mv_palette_release(ties)==MV_OK);
    assert(mv_palette_clone(p,&clone)==MV_OK);
    assert(mv_palette_rotate(p,1,3,INT64_MIN)==MV_OK);
    assert(mv_palette_get(clone,1,&c)==MV_OK&&same(c,(MvColor){250,0,0,90}));
    assert(mv_palette_rotate(p,0,4,1)==MV_INVALID_ARGUMENT);
    assert(mv_palette_rotate(p,0,1,INT64_MIN)==MV_OK);
    assert(mv_palette_retain(p)==MV_OK&&mv_palette_release(p)==MV_OK);
    assert(mv_palette_release(p)==MV_OK);
    assert(mv_palette_release(clone)==MV_OK);
    return 0;
}
