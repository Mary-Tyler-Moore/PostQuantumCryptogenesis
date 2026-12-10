#include "web_http.h"
#include "n10_geometry.h"
#include <string.h>
/* SGDK does not supply ISO memcmp/memmove. These byte loops also avoid
 * alignment assumptions on the 68000. Move is used only to shift left. */
static int bytes_compare(const void *left,const void *right,size_t n){const uint8_t *a=left,*b=right;size_t i;for(i=0;i<n;i++)if(a[i]!=b[i])return a[i]<b[i]?-1:1;return 0;}
static void bytes_move(uint8_t *to,const uint8_t *from,size_t n){size_t i;for(i=0;i<n;i++)to[i]=from[i];}
static uint16_t rd16(const uint8_t *p){return (uint16_t)(((uint16_t)p[0]<<8)|p[1]);}
static uint32_t rd32(const uint8_t *p){return ((uint32_t)rd16(p)<<16)|rd16(p+2);}
static void wr16(uint8_t *p,uint16_t n){p[0]=(uint8_t)(n>>8);p[1]=(uint8_t)n;}
static void wr32(uint8_t *p,uint32_t n){wr16(p,(uint16_t)(n>>16));wr16(p+2,(uint16_t)n);}
static void clear_http(N10Http *s){memset(s->request,0,sizeof(s->request));memset(s->response,0,sizeof(s->response));s->receiving=0;s->ready=0;s->total=0;s->cursor=0;s->response_length=0;s->read_offset=0;}
void n10_init(N10Http *s){memset(s,0,sizeof(*s));n10_geometry_init(&s->store.g.geometry);n10_gallery_init(&s->store.g.gallery);n10_pattern_init(&s->store.g.pattern);s->video_edges=1;}
void n10_tick(N10Http *s,uint32_t now){
 if(s->used && ((uint32_t)(now-s->last_byte)>=120u || (uint32_t)(now-s->search_start)>=120u)){s->used=0;s->discarded=0;s->errors++;}
 if((s->receiving || s->ready) && ((uint32_t)(now-s->progress)>=1200u || (uint32_t)(now-s->began)>=3600u)){clear_http(s);s->cached=0;s->errors++;}
 if(s->token && (uint32_t)(now-s->session_at)>=36000u){clear_http(s);s->token=0;s->cached=0;s->errors++;}
}
/* Bounded append. No printf, allocation, request reflection or SGDK types. */
typedef struct {uint8_t *p;uint16_t n,cap;uint8_t failed;} Writer;
static void text(Writer *w,const char *p){while(*p){if(w->n>=w->cap){w->failed=1;return;}w->p[w->n++]=(uint8_t)*p++;}}
static void number(Writer *w,uint32_t n){char b[11];uint8_t i=0;do{b[i++]=(char)('0'+n%10u);n/=10u;}while(n);while(i){char t[2];t[0]=b[--i];t[1]=0;text(w,t);}}
static int equal_ci(const uint8_t *a,uint16_t n,const char *b){uint16_t i;for(i=0;i<n;i++){uint8_t c=a[i];if(c>='A' && c<='Z')c=(uint8_t)(c+32);if(!b[i] || c!=(uint8_t)b[i])return 0;}return !b[n];}
static int token_char(uint8_t c){return (c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-';}
static unsigned parse(const uint8_t *p,uint16_t n){
 uint16_t end=0,a,b,i,colon,v,hosts=0,lengths=0;int root,modern;
 if(n<4 || bytes_compare(p+n-4,"\r\n\r\n",4))return 400;
 while(end+1u<n && !(p[end]=='\r'&&p[end+1]=='\n'))end++;
 for(a=0;a<end && p[a]!=' ';a++){}
 if(a==end)return 400;
 if(a!=3 || bytes_compare(p,"GET",3))return 405;
 for(b=(uint16_t)(a+1);b<end && p[b]!=' ';b++){}
 if(b==end || b==a+1 || b-a-1>256 || p[a+1]!='/')return 400;
 for(i=(uint16_t)(a+1);i<b;i++)if(p[i]<33 || p[i]>126 || p[i]=='#')return 400;
 root=(p[a+2]==' ' || p[a+2]=='?');
 modern=(end-b-1==8 && !bytes_compare(p+b+1,"HTTP/1.1",8));
 if(!modern && !(end-b-1==8 && !bytes_compare(p+b+1,"HTTP/1.0",8)))return 400;
 a=(uint16_t)(end+2);
 while(a<n-2){
  for(end=a;end+1u<n && !(p[end]=='\r'&&p[end+1]=='\n');end++){}
  if(end+1u>=n || end==a)return 400;
  for(colon=a;colon<end && p[colon]!=':';colon++)if(!token_char(p[colon]))return 400;
  if(colon==a || colon==end)return 400;
  v=(uint16_t)(colon+1);while(v<end && (p[v]==' '||p[v]=='\t'))v++;
  for(i=v;i<end;i++)if((p[i]<32 && p[i]!='\t')||p[i]>126)return 400;
  if(equal_ci(p+a,(uint16_t)(colon-a),"host")){if(++hosts!=1 || v==end)return 400;}
  if(equal_ci(p+a,(uint16_t)(colon-a),"transfer-encoding"))return 400;
  if(equal_ci(p+a,(uint16_t)(colon-a),"content-length")){if(++lengths!=1 || end-v!=1 || p[v]!='0')return 400;}
  a=(uint16_t)(end+2);
 }
 if(a!=n-2 || (modern && hosts!=1))return 400;
 return root?200:404;
}
static void generate(N10Http *s,uint32_t now,const char *build){
 unsigned code=parse(s->request,s->total);uint16_t body_length;Writer body={s->response,0,N10_RESPONSE,0};
 const char *status=code==200?"200 OK":code==404?"404 Not Found":code==405?"405 Method Not Allowed":"400 Bad Request";
 uint8_t content[512];Writer h={s->response,0,N10_RESPONSE,0};
 body.p=content;body.cap=sizeof(content);s->http_count++;s->generated_at=now;
 text(&body,"<!doctype html><html lang=\"en\"><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width\"><title>Cryptogenesis</title><style>body{background:#101318;color:#c3c8ce;font:16px/1.6 monospace;margin:2em}h1{color:#0092db;font-size:1em}</style><h1>Cryptogenesis</h1><p>");
 text(&body,code==200?"Served by a Sega Genesis. <a href=\"/tesseract\">Open tesseract</a>":code==404?"404 Not Found":code==405?"405 Method Not Allowed":"400 Bad Request");
 text(&body,"</p><p>Build: ");text(&body,build);text(&body,"<br>Uptime VB: ");number(&body,now);text(&body,"<br>Request: ");number(&body,s->http_count);text(&body,"</p></html>\n");body_length=body.n;
 text(&h,"HTTP/1.1 ");text(&h,status);text(&h,"\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: ");number(&h,body_length);text(&h,"\r\nX-Genesis-Request: ");number(&h,s->http_count);text(&h,"\r\n\r\n");
 if(body.failed || h.failed || (uint32_t)h.n+body_length>N10_RESPONSE){s->response_length=0;s->ready=0;s->errors++;return;}
 memcpy(s->response+h.n,content,body_length);s->response_length=(uint16_t)(h.n+body_length);s->ready=1;s->read_offset=0;s->receiving=0;s->progress=now;
}
static void enter_geometry(N10Http *s){if(s->lab_active){lab_clear(&s->store,sizeof(s->store));n10_geometry_init(&s->store.g.geometry);n10_gallery_init(&s->store.g.gallery);n10_pattern_init(&s->store.g.pattern);s->lab_active=0;}}
static void dispatch(N10Http *s,const uint8_t *r,uint32_t now,const char *build,uint8_t *out){
 uint8_t cmd=r[4],len=r[15],status=0;uint16_t total=rd16(r+16),offset=rd16(r+18),i,n;uint32_t id=rd32(r+6),token=rd32(r+10);int sequence=0;
 memset(out,0,40);memcpy(out,r,22);out[2]=1;out[3]=2;out[5]=0;out[15]=0;wr32(out+10,s->token);
 if(r[2]!=1 || r[3]!=1 || !(cmd==1||cmd==7||cmd==8||cmd==21||cmd==22||cmd==23||cmd==24||cmd==31||cmd==32||cmd==33||cmd==34||cmd==35||cmd==36||cmd==37||cmd==40||cmd==41||cmd==50||cmd==51||cmd==52||cmd==53)){status=2;goto done;}
 if(r[5] || r[14] || len>16 || r[20] || r[21]){status=1;goto done;}
 for(i=len;i<16;i++)if(r[22+i]){status=1;goto done;}
 if(s->cached && id==s->last_id && !bytes_compare(r,s->previous,40) && (token==s->token || cmd==1)){memcpy(out,s->reply,40);s->session_at=now;return;}
 if(cmd==1){
  uint32_t fresh=rd32(r+22);
  if(id!=1||token||total||offset||len!=5||!fresh||fresh==s->token||r[26]!=16){status=1;goto done;}
  clear_http(s);s->token=fresh;s->last_id=0;wr32(out+10,fresh);out[15]=5;out[22]=16;wr16(out+23,N10_CAPABILITIES);wr16(out+25,N10_REQUEST);sequence=1;
 }else{
  if(!s->token||token!=s->token){status=3;goto done;}
  if(!id||id==0xffffffffu||id!=s->last_id+1u){status=4;goto done;}sequence=1;
  if(cmd>=31&&cmd<=41)enter_geometry(s);
  if(cmd==7){if(len||total||offset){status=1;goto done;}clear_http(s);}
  else if(cmd==8){if(len||total||offset){status=1;goto done;}out[15]=12;memcpy(out+22,build,12);}
  else if(cmd==53){if(len||total||offset){status=1;goto done;}out[15]=16;wr32(out+22,now);}
  else if(cmd==50){
   if(len!=6||total||offset||!web_lab_valid(r+22)){status=1;goto done;}
   if(!s->lab_active){lab_clear(&s->store,sizeof(s->store));s->lab_active=1;}
   if(!web_lab_action(&s->store.lab,r+22,now)){status=6;goto done;}
   s->video_scene=r[22];s->video_revision++;out[15]=16;memcpy(out+22,s->store.lab.wire,16);
  }
  else if(cmd==51){if(len||total||offset||!s->lab_active){status=6;goto done;}out[15]=16;memcpy(out+22,s->store.lab.wire,16);}
  else if(cmd==52){if(len!=2||total||offset||!s->lab_active||rd16(r+22)!=s->store.lab.length){status=6;goto done;}}
  else if(cmd==31){if(len!=2||total||offset||r[22]>1||r[23]>1){status=1;goto done;}n10_geometry_update(&s->store.g.geometry,r[22],r[23],now);s->video_scene=0;s->video_revision++;}
  else if(cmd==32){if(len!=2||total||offset||r[22]<1||r[22]>3||(r[22]!=3&&r[23])||(r[22]==3&&(r[23]<3||r[23]>16))){status=1;goto done;}n10_gallery_prepare(&s->store.g.gallery,r[22],r[23],now);s->video_scene=r[22];s->video_edges=(uint16_t)(r[22]!=2);s->video_revision++;}
  else if(cmd==33){if(len!=1||total||offset||r[22]>2){status=1;goto done;}if(s->store.g.gallery.scene!=1)n10_gallery_prepare(&s->store.g.gallery,1,0,now);n10_gallery_orbit(&s->store.g.gallery,r[22],now,out+22);s->video_scene=1;s->video_revision++;out[15]=16;}
  else if(cmd==34){if(len!=1||total||offset||r[22]>1){status=1;goto done;}n10_geometry_step(&s->store.g.geometry,-1,r[22],now);s->video_scene=0;s->video_revision++;}
  else if(cmd==35||cmd==36){
   uint8_t scene=r[22],direction=cmd==36?r[23]:0,plane=cmd==36?r[24]:r[23];
   if(len!=(cmd==35?2:3)||total||offset||scene<4||scene>5||direction>2||plane>=(scene==4?3:15)){status=1;goto done;}
   n10_gallery_wireframe(&s->store.g.gallery,scene,direction,plane,(uint8_t)(cmd==35),now);s->video_scene=scene;s->video_revision++;
  }
  else if(cmd==37){
   uint8_t scene=r[22],edges=r[23],sides=r[24];
   if(len!=3||total||offset||scene<1||scene>3||edges>1||(scene!=3&&sides)||(scene==3&&(sides<3||sides>16))){status=1;goto done;}
   n10_gallery_prepare(&s->store.g.gallery,scene,sides,now);s->video_scene=scene;s->video_edges=edges;s->video_revision++;
   out[15]=16;memcpy(out+22,s->store.g.gallery.wire,16);
  }
  else if(cmd==40){
   if(len!=5||total||offset||!n10_pattern_build(&s->store.g.pattern,r[22],(int16_t)(r[23]-4),r[24],r[25],r[26],now)){status=1;goto done;}
   s->video_scene=6;s->video_revision++;out[15]=16;memcpy(out+22,s->store.g.pattern.wire,16);
  }
  else if(cmd==41){if(len!=2||total||offset||rd16(r+22)!=s->store.g.pattern.length||!s->store.g.pattern.length){status=1;goto done;}}
  else if(cmd==21){if(len||!total||total>N10_REQUEST||offset){status=1;goto done;}clear_http(s);s->total=total;s->receiving=1;s->progress=now;s->began=now;}
  else if(cmd==22){
   if(!s->receiving||total!=s->total||offset!=s->cursor||!len||len>16||offset>=total||len>total-offset){status=6;goto done;}
   memcpy(s->request+offset,r+22,len);s->cursor=(uint16_t)(s->cursor+len);s->progress=now;
   if(s->cursor==total)generate(s,now,build);
  }else if(cmd==24){if(len||total||offset||!s->ready){status=6;goto done;}out[15]=10;wr16(out+22,s->response_length);wr32(out+24,s->generated_at);wr32(out+28,s->http_count);}
  else if(cmd==23){
   if(len||!s->ready||total!=s->response_length||offset!=s->read_offset||offset>=total){status=6;goto done;}
   n=(uint16_t)(total-offset);if(n>16)n=16;out[15]=(uint8_t)n;memcpy(out+22,s->response+offset,n);s->read_offset=(uint16_t)(offset+n);s->progress=now;
  }
 }
 done:out[5]=status;if(status){out[15]=0;memset(out+22,0,16);s->errors++;}wr16(out+38,n03_crc(out,38));
 if(sequence){s->last_id=id;s->completed++;s->session_at=now;s->cached=1;memcpy(s->previous,r,40);memcpy(s->reply,out,40);}
}
int n10_byte(N10Http *s,uint8_t byte,uint32_t now,const char *build,uint8_t out[40]){
 n10_tick(s,now);if(!s->used)s->search_start=now;s->input[s->used++]=byte;s->last_byte=now;
 while(s->used>=2 && (s->input[0]!=0xc3||s->input[1]!=0x5a)){s->used--;bytes_move(s->input,s->input+1,s->used);if(++s->discarded>=4096){s->used=0;s->discarded=0;s->errors++;break;}}
 if(s->used<40)return 0;
 if(n03_crc(s->input,38)!=rd16(s->input+38)){bytes_move(s->input,s->input+1,39);s->used=39;s->errors++;return 0;}
 s->used=0;s->discarded=0;dispatch(s,s->input,now,build,out);memset(s->input,0,40);return 1;
}
