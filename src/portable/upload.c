#include "plot.h"
void upload_init(Upload *q) { q->count=0; q->scan=0; }
void upload_prepare(Upload *q, Plot *p)
{
    uint16_t tested,id,i; uint8_t *dst=(uint8_t *)q->snapshot;
    if(q->count) return;
    for(tested=0;tested<PLOT_TILES && q->count<UPLOAD_TILES;tested++) {
        id=q->scan; q->scan=(uint16_t)((q->scan+1)%PLOT_TILES);
        if(!(p->dirty[id>>3]&(1u<<(id&7)))) continue;
        p->dirty[id>>3]&=(uint8_t)~(1u<<(id&7));
        q->ids[q->count]=id;
        for(i=0;i<32;i++) dst[q->count*32+i]=p->pixels[id*32+i];
        q->count++;
    }
}
void upload_complete(Upload *q) { q->count=0; }
void upload_retry(Upload *q, Plot *p, uint16_t first)
{
    uint16_t i,id;
    for(i=first;i<q->count;i++) { id=q->ids[i]; p->dirty[id>>3]|=(uint8_t)(1u<<(id&7)); }
    q->count=first;
}
