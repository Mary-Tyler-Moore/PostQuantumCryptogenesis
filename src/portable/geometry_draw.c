#include "geometry_draw.h"
void wireframe_draw(Plot *p,const Mesh *m,const Projection *v,uint16_t first,uint16_t count)
{
    uint16_t i,a,b,end=(uint16_t)(first+count);if(end>m->edges) end=m->edges;
    for(i=first;i<end;i++) { a=m->edge[i][0];b=m->edge[i][1];
        plot_line(p,v->xy[a][0],v->xy[a][1],v->xy[b][0],v->xy[b][1],(uint8_t)(1+i%2));
    }
}
