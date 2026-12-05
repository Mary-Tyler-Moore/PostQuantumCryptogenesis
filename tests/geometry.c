#include "../src/portable/geometry_draw.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
/* Tolerances fixed before target captures: rotation component .008 world,
 * norm .015 world, projection .75 pixel, axis norm/dot .00015. */
#define PI 3.14159265358979323846
static unsigned checks;
static double worst_rot,worst_norm,worst_pixel,worst_axis;
#define CHECK(c) do { checks++; if(!(c)) { fprintf(stderr,"geometry check %u line %d: %s\n",checks,__LINE__,#c);exit(1); } } while(0)
static void reference_axes(unsigned n,double a[2][8])
{
    unsigned i;double norm=0,dot=0;
    memset(a,0,sizeof(double)*16);
    for(i=0;i<n;i++) { a[0][i]=cos((i+.3)*1.7);a[1][i]=sin((i+.7)*1.1);norm+=a[0][i]*a[0][i]; }
    norm=sqrt(norm);for(i=0;i<n;i++) { a[0][i]/=norm;dot+=a[0][i]*a[1][i]; }
    norm=0;for(i=0;i<n;i++) { a[1][i]-=dot*a[0][i];norm+=a[1][i]*a[1][i]; }
    norm=sqrt(norm);for(i=0;i<n;i++) a[1][i]/=norm;
}
static void numerical(void)
{
    unsigned n,t,i,k,angle,plane,a,b;int16_t in[8],rot[8],back[8],ax[2][8],screen[2];
    double ref[8],axes[2][8],s,c,x,y,err,n0,n1,dot,norm;
    for(n=2;n<=8;n++) {
        reference_axes(n,axes);geo_axes((uint16_t)n,ax);
        for(k=0;k<3;k++) {
            dot=0;for(i=0;i<n;i++) dot+=(ax[k==1 ? 1 : 0][i]/16384.0)*(ax[k==0 ? 0 : 1][i]/16384.0);
            err=fabs(dot-(k==2 ? 0 : 1));if(err>worst_axis) worst_axis=err;CHECK(err<.00015);
        }
        for(t=0;t<300;t++) {
            /* Includes signed bounds, identity and quarter turns, arbitrary angles. */
            for(i=0;i<n;i++) in[i]=(int16_t)(t<4 ? ((t+i)%2 ? 8192 : -8192) : (int32_t)((t*7919u+i*6151u)%16385u)-8192);
            angle=t<4 ? t*64 : t%256;plane=t%(n*(n-1)/2);
            /* Avoid alias/alignment dependence of unsigned vs uint16_t. */
            { uint16_t aa=0,bb=1;geo_plane((uint16_t)n,(uint16_t)plane,&aa,&bb);a=aa;b=bb; }
            s=sin(angle*2*PI/256);c=cos(angle*2*PI/256);
            for(i=0;i<n;i++) ref[i]=in[i]/256.0;
            x=ref[a];y=ref[b];ref[a]=x*c-y*s;ref[b]=x*s+y*c;
            geo_rotate(in,rot,(uint16_t)n,(uint16_t)a,(uint16_t)b,(uint16_t)angle);
            n0=0;n1=0;
            for(i=0;i<n;i++) {
                err=fabs(rot[i]/256.0-ref[i]);if(err>worst_rot) worst_rot=err;CHECK(err<.008);
                n0+=(in[i]/256.0)*(in[i]/256.0);n1+=(rot[i]/256.0)*(rot[i]/256.0);
            }
            norm=fabs(sqrt(n1)-sqrt(n0));if(norm>worst_norm) worst_norm=norm;CHECK(norm<.015);
            geo_project(rot,(uint16_t)n,(const int16_t (*)[8])ax,16,screen);
            for(k=0;k<2;k++) {
                dot=0;for(i=0;i<n;i++) dot+=ref[i]*axes[k][i];
                x=k ? 64-dot*16 : 128+dot*16;err=fabs(screen[k]-x);
                if(err>worst_pixel) worst_pixel=err;
                CHECK(err<.75);
            }
            geo_rotate(in,back,(uint16_t)n,(uint16_t)a,(uint16_t)b,(uint16_t)(angle+256));
            CHECK(memcmp(rot,back,n*sizeof(int16_t))==0);
            if(angle%64==0) {
                geo_rotate(rot,back,(uint16_t)n,(uint16_t)a,(uint16_t)b,(uint16_t)(256-angle));
                CHECK(memcmp(in,back,n*sizeof(int16_t))==0);
            }
        }
    }
}
static Mesh mesh;
static Projection cache;
static Plot plot;
static void fixtures(const char *dir)
{
    unsigned kind,i,j,k,a,b;int32_t length,d;char path[512];FILE *f;Lattice l;int16_t line[4],before[2],after[2];uint8_t color;
    const unsigned vertices[]={27,16,64,12},edges[]={54,32,192,60};
    for(kind=0;kind<4;kind++) {
        geo_mesh(&mesh,(uint16_t)kind);CHECK(mesh.vertices==vertices[kind]);CHECK(mesh.edges==edges[kind]);
        if(kind==1 || kind==2) for(i=0;i<mesh.vertices;i++) for(j=0;j<mesh.dim;j++)
            CHECK(mesh.vertex[i][j]==((i&(1u<<j)) ? 512 : -512));
        if(kind==0) for(j=0;j<3;j++) {
            CHECK(mesh.vertex[0][j]==-512);CHECK(mesh.vertex[13][j]==0);CHECK(mesh.vertex[26][j]==512);
        }
        if(kind==3) for(i=0;i<mesh.vertices;i++) {
            length=0;for(j=0;j<6;j++) length+=(int32_t)mesh.vertex[i][j]*mesh.vertex[i][j];
            CHECK(length==768*768);
        }
        for(i=0;i<mesh.edges;i++) {
            a=mesh.edge[i][0];b=mesh.edge[i][1];CHECK(a<b && b<mesh.vertices);
            for(j=0;j<i;j++) CHECK(mesh.edge[j][0]!=a || mesh.edge[j][1]!=b);
            if(kind==1 || kind==2) { k=a^b;CHECK(k && !(k&(k-1))); }
            length=0;for(k=0;k<mesh.dim;k++) { d=(int32_t)mesh.vertex[a][k]-mesh.vertex[b][k];length+=d*d; }
            CHECK(length==(kind==0 ? 512*512 : kind==3 ? 2*768*768 : 1024*1024));
        }
    }
    for(i=0;i<2;i++) for(j=0;j<9;j++) for(k=0;k<9;k++) {
        lattice_init(&l,(uint16_t)i);l.i=(int16_t)((int)j-4);l.j=(int16_t)((int)k-4);
        lattice_world(&l,before);lattice_change(&l,1);CHECK(l.i==(int)j-(int)k);lattice_world(&l,after);
        CHECK(memcmp(before,after,sizeof before)==0);lattice_change(&l,0);CHECK(l.i==(int)j-4);CHECK(l.j==(int)k-4);
    }
    if(!dir) return;
    for(kind=0;kind<29;kind++) {
        plot_init(&plot);plot_clear(&plot,0);
        if(kind<4 || (kind>=8 && kind<26)) {
            geo_mesh(&mesh,(uint16_t)(kind<4 ? kind : 2));
            geo_cache(&mesh,&cache,(uint16_t)(kind>=8 ? ((kind-8)%16)*16 : 0),(uint16_t)(kind>=24 ? 1 : 0),10);
            wireframe_draw(&plot,&mesh,&cache,0,mesh.edges);
        }
        else {
            lattice_init(&l,0);
            if(kind==5 || kind==6 || kind==26 || kind==27) { l.basis[0][0]=22;l.basis[0][1]=2;l.basis[1][0]=2;l.basis[1][1]=22; }
            if(kind==6 || kind==27) lattice_change(&l,1);
            if(kind==7 || kind==28) lattice_init(&l,1);
            if(kind==26 || kind==27) l.zoom=2;
            if(kind==28) { l.i=2;l.j=2; }
            for(i=0;i<LATTICE_SEGMENTS;i++) { lattice_segment(&l,(uint16_t)i,line,&color);plot_line(&plot,line[0],line[1],line[2],line[3],color); }
        }
        snprintf(path,sizeof path,"%s/geometry-%u.pgm",dir,kind);f=fopen(path,"wb");CHECK(f!=NULL);fprintf(f,"P5\n256 128\n255\n");
        for(j=0;j<128;j++) for(i=0;i<256;i++) CHECK(fputc(plot_get(&plot,(uint16_t)i,(uint16_t)j),f)!=EOF);
        CHECK(fclose(f)==0);
    }
}
int main(int argc,char **argv)
{
    CHECK(geo_sin((uint16_t)-17)==-geo_sin(17));
    numerical();fixtures(argc>1 ? argv[1] : NULL);
    printf("{\"checks\":%u,\"rotation_world_max\":%.9f,\"norm_world_max\":%.9f,\"projection_pixel_max\":%.9f,\"axis_error_max\":%.9f,\"tolerances\":[0.008,0.015,0.75,0.00015]}\n",checks,worst_rot,worst_norm,worst_pixel,worst_axis);
    return 0;
}
