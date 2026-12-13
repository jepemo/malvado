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
#include "malvado/color.h"
#include <math.h>
#include <stdint.h>

static unsigned char byte_round(double v) {
    double whole = floor(v), fraction = v - whole;
    return (unsigned char)(whole + (fraction >= 0.5));
}
static int valid_unit(double x) { return isfinite(x) && x >= 0.0 && x <= 1.0; }
static double wrap_hue(double h) { double r = fmod(h, 360.0); return r < 0.0 ? r + 360.0 : r; }

MvResult mv_color_rgb(uint32_t r,uint32_t g,uint32_t b,MvColor *out) { return mv_color_rgba(r,g,b,255,out); }
MvResult mv_color_rgba(uint32_t r,uint32_t g,uint32_t b,uint32_t a,MvColor *out) {
    if (!out || r>255 || g>255 || b>255 || a>255) return MV_INVALID_ARGUMENT;
    *out=(MvColor){(unsigned char)r,(unsigned char)g,(unsigned char)b,(unsigned char)a}; return MV_OK;
}
static void hsv_rgb(double h,double s,double v,unsigned char a,MvColor *out) {
    double c=v*s, x=c*(1.0-fabs(fmod(h/60.0,2.0)-1.0)), m=v-c;
    double r=0,g=0,b=0;
    if(h<60){r=c;g=x;} else if(h<120){r=x;g=c;} else if(h<180){g=c;b=x;}
    else if(h<240){g=x;b=c;} else if(h<300){r=x;b=c;} else {r=c;b=x;}
    *out=(MvColor){byte_round((r+m)*255),byte_round((g+m)*255),byte_round((b+m)*255),a};
}
MvResult mv_color_hsv(double h,double s,double v,uint32_t a,MvColor *out) {
    if(!out || !isfinite(h) || !valid_unit(s) || !valid_unit(v) || a>255) return MV_INVALID_ARGUMENT;
    MvColor c; hsv_rgb(wrap_hue(h),s,v,(unsigned char)a,&c); *out=c; return MV_OK;
}
MvResult mv_color_hsl(double h,double s,double l,uint32_t a,MvColor *out) {
    if(!out || !isfinite(h) || !valid_unit(s) || !valid_unit(l) || a>255) return MV_INVALID_ARGUMENT;
    double v=l+s*fmin(l,1.0-l); double vs=v==0?0:2.0*(1.0-l/v);
    MvColor c; hsv_rgb(wrap_hue(h),vs,v,(unsigned char)a,&c); *out=c; return MV_OK;
}
static MvResult to_hsv(MvColor c,double *h,double *s,double *v,unsigned char *a,int hsl) {
    if(!h||!s||!v||!a||(void*)h==(void*)s||(void*)h==(void*)v||(void*)h==(void*)a||
       (void*)s==(void*)v||(void*)s==(void*)a||(void*)v==(void*)a) return MV_INVALID_ARGUMENT;
    double r=c.r/255.0,g=c.g/255.0,b=c.b/255.0,max=fmax(r,fmax(g,b)),min=fmin(r,fmin(g,b)),d=max-min;
    double hue=0,sat=0,val=max;
    if(d!=0){if(max==r) hue=60.0*fmod((g-b)/d,6.0); else if(max==g) hue=60.0*((b-r)/d+2.0); else hue=60.0*((r-g)/d+4.0); if(hue<0)hue+=360.0; if(hue>=360.0)hue=0.0;}
    if(hsl){val=(max+min)/2.0; sat=d==0?0:d/(max+min<=1.0?max+min:2.0-max-min);}
    else sat=max==0?0:d/max;
    *h=hue;*s=sat;*v=val;*a=c.a;return MV_OK;
}
MvResult mv_color_to_hsv(MvColor c,double*h,double*s,double*v,unsigned char*a){return to_hsv(c,h,s,v,a,0);}
MvResult mv_color_to_hsl(MvColor c,double*h,double*s,double*l,unsigned char*a){return to_hsv(c,h,s,l,a,1);}
MvResult mv_color_from_hex(const char *t,size_t n,MvColor *out){
    if(!t||!out||(n!=7&&n!=9)||t[0]!='#')return MV_INVALID_ARGUMENT;
    unsigned char ch[4]={0,0,0,255};
    for(size_t i=1;i<n;i+=2){int v[2];for(int j=0;j<2;j++){unsigned char q=(unsigned char)t[i+j];if(q>='0'&&q<='9')v[j]=q-'0';else if(q>='A'&&q<='F')v[j]=q-'A'+10;else if(q>='a'&&q<='f')v[j]=q-'a'+10;else return MV_INVALID_ARGUMENT;}ch[(i-1)/2]=(unsigned char)(v[0]*16+v[1]);}
    *out=(MvColor){ch[0],ch[1],ch[2],ch[3]};return MV_OK;
}
MvResult mv_color_to_hex(MvColor c,char*out,size_t cap){
    static const char hex[]="0123456789ABCDEF";size_t n=c.a==255?7:9;
    if(!out)return MV_INVALID_ARGUMENT;if(cap<n+1)return MV_BUFFER_TOO_SMALL;
    unsigned char v[]={c.r,c.g,c.b,c.a};out[0]='#';size_t p=1;for(size_t i=0;i<(n==7?3:4);i++){out[p++]=hex[v[i]>>4];out[p++]=hex[v[i]&15];}out[p]='\0';return MV_OK;
}
static MvResult blend(MvColor a,MvColor b,double t,MvColor*out){if(!out||!isfinite(t)||t<0||t>1)return MV_INVALID_ARGUMENT;MvColor c={byte_round(a.r+(b.r-a.r)*t),byte_round(a.g+(b.g-a.g)*t),byte_round(a.b+(b.b-a.b)*t),byte_round(a.a+(b.a-a.a)*t)};*out=c;return MV_OK;}
MvResult mv_color_lerp(MvColor a,MvColor b,double t,MvColor*out){return blend(a,b,t,out);}
MvResult mv_color_lighten(MvColor c,double t,MvColor*out){return blend(c,(MvColor){255,255,255,c.a},t,out);}
MvResult mv_color_darken(MvColor c,double t,MvColor*out){return blend(c,(MvColor){0,0,0,c.a},t,out);}
MvColor mv_color_grayscale(MvColor c){unsigned char y=byte_round((2126.0*c.r+7152.0*c.g+722.0*c.b)/10000.0);return(MvColor){y,y,y,c.a};}
MvResult mv_color_with_alpha(MvColor c,uint32_t a,MvColor*out){if(!out||a>255)return MV_INVALID_ARGUMENT;c.a=(unsigned char)a;*out=c;return MV_OK;}
