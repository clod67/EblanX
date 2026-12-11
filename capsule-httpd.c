/* Tiny static + stats HTTP server for VK Capsule / AArch64 Linux 4.4+.
 * Freestanding: no libc, no dynamic loader. GET/HEAD, MIME types, safe paths.
 * Root: /data/capsule/www  Port: 8080  Live stats: /api/stats
 */
typedef unsigned long u64;
typedef unsigned int u32;
typedef unsigned short u16;
typedef long s64;

static inline s64 sc6(s64 n,s64 a,s64 b,s64 c,s64 d,s64 e,s64 f){
 register s64 x0 __asm__("x0")=a; register s64 x1 __asm__("x1")=b;
 register s64 x2 __asm__("x2")=c; register s64 x3 __asm__("x3")=d;
 register s64 x4 __asm__("x4")=e; register s64 x5 __asm__("x5")=f;
 register s64 x8 __asm__("x8")=n;
 __asm__ volatile("svc 0":"+r"(x0):"r"(x1),"r"(x2),"r"(x3),"r"(x4),"r"(x5),"r"(x8):"memory"); return x0;
}
static inline s64 sc3(s64 n,s64 a,s64 b,s64 c){return sc6(n,a,b,c,0,0,0);}
static inline s64 sc2(s64 n,s64 a,s64 b){return sc6(n,a,b,0,0,0,0);}
static inline s64 sc1(s64 n,s64 a){return sc6(n,a,0,0,0,0,0);}
static s64 slen(const char *s){s64 n=0;while(s[n])n++;return n;}
static int eq(const char*a,const char*b){while(*a&&*b&&*a==*b){a++;b++;}return *a==*b;}
static int starts(const char*a,const char*b){while(*b){if(*a++!=*b++)return 0;}return 1;}
static s64 sendall(s64 fd,const char*p,u64 n){u64 k=0;while(k<n){s64 r=sc6(206,fd,(s64)(p+k),n-k,0x4000,0,0);if(r<=0)return r;k+=(u64)r;}return k;}
static void putsfd(s64 fd,const char*s){sendall(fd,s,slen(s));}
static void num(s64 fd,u64 n){char b[24];int i=0;do{b[i++]='0'+n%10;n/=10;}while(n&&i<23);while(i)sendall(fd,&b[--i],1);}
static const char root[]="/data/capsule/www";
static const char *mime(const char*p){const char*e=p;while(*p){if(*p=='.')e=p+1;p++;}if(eq(e,"html")||eq(e,"htm"))return "text/html; charset=utf-8";if(eq(e,"css"))return "text/css; charset=utf-8";if(eq(e,"js"))return "application/javascript";if(eq(e,"json"))return "application/json";if(eq(e,"svg"))return "image/svg+xml";if(eq(e,"png"))return "image/png";if(eq(e,"jpg")||eq(e,"jpeg"))return "image/jpeg";if(eq(e,"gif"))return "image/gif";if(eq(e,"ico"))return "image/x-icon";if(eq(e,"txt"))return "text/plain; charset=utf-8";if(eq(e,"pdf"))return "application/pdf";if(eq(e,"wasm"))return "application/wasm";return "application/octet-stream";}
static void response(s64 c,int code,const char*reason,const char*body){u64 n=slen(body);putsfd(c,"HTTP/1.1 ");num(c,code);putsfd(c," ");putsfd(c,reason);putsfd(c,"\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Length: ");num(c,n);putsfd(c,"\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\n\r\n");sendall(c,body,n);}

/* ---------------------------------------------------------------- JSON --- */
#define JBUF 24576
static char jbuf[JBUF];
static int jl;
static void jput(const char *s){while(*s&&jl<JBUF-1)jbuf[jl++]=*s++;}
static void jchr(char ch){if(jl<JBUF-1)jbuf[jl++]=ch;}
static void jq(const char *s){jchr('"');while(*s){unsigned char ch=(unsigned char)*s++;if(ch=='"'||ch=='\\'){jchr('\\');jchr((char)ch);}else if(ch<32||ch>126)jchr('?');else jchr((char)ch);}jchr('"');}
static void ju(u64 v){char b[24];int i=0;if(!v){jchr('0');return;}while(v){b[i++]=(char)('0'+v%10);v/=10;}while(i)jchr(b[--i]);}
static void js64(s64 v){if(v<0){jchr('-');ju((u64)(-v));}else ju((u64)v);}
static void jperm(u64 p){ju(p/10);jchr('.');jchr((char)('0'+p%10));}
static void jmilli(s64 m){if(m<0){jput("-1");return;}ju((u64)(m/1000));jchr('.');u64 f=(u64)(m%1000);jchr((char)('0'+f/100));jchr((char)('0'+(f/10)%10));jchr((char)('0'+f%10));}

/* ------------------------------------------------------- helpers /proc --- */
static const char *skipspace(const char *p){while(*p==' '||*p=='\t'||*p=='\n'||*p=='\r')p++;return p;}
static u64 unum(const char **pp){const char *p=*pp;u64 x=0;int any=0;while(*p>='0'&&*p<='9'){x=x*10+(u64)(*p-'0');p++;any=1;}if(!any)return 0;*pp=p;return x;}
static s64 readfile(const char *path,char *buf,u64 cap){
 s64 fd=sc6(56,(s64)-100,(s64)path,0,0,0,0);
 if(fd<0)return -1;
 u64 n=0;
 while(n+1<cap){s64 r=sc3(63,fd,(s64)(buf+n),cap-1-n);if(r<=0)break;n+=(u64)r;}
 sc1(57,fd);
 buf[n]=0;
 return (s64)n;
}
/* Split next line in *pp into place; returns 0 at end of buffer. */
static int nextline(char **pp,char **line){
 char *p=*pp;if(!*p)return 0;
 char *ls=p;
 while(*p&&*p!='\n')p++;
 if(*p=='\n'){*p=0;p++;}else if(!*p){*pp=p;*line=ls;return 1;}
 *pp=p;*line=ls;return 1;
}

/* ---------------------------------------------------------------- CPU --- */
#define MAXCPU 8
static u64 g_ct[1+MAXCPU],g_ci[1+MAXCPU];
static u64 p_ct[1+MAXCPU],p_ci[1+MAXCPU];
static int g_cores;
static void cpu_sample(void){
 char b[8192];
 int i;
 for(i=0;i<=MAXCPU;i++){g_ct[i]=0;g_ci[i]=0;}
 g_cores=0;
 if(readfile("/proc/stat",b,sizeof(b))<=0)return;
 char *p=b,*line;
 while(nextline(&p,&line)){
  if(!starts(line,"cpu"))break;
  char *q=line+3;
  int slot=0;
  if(*q>='0'&&*q<='9'){u64 k=unum((const char**)&q);slot=(int)k+1;if(slot>MAXCPU)continue;if((int)k>g_cores)g_cores=(int)k;}
  u64 v[8]={0,0,0,0,0,0,0,0};
  int vi=0;
  while(vi<8){q=(char*)skipspace(q);if(*q<'0'||*q>'9')break;v[vi++]=unum((const char**)&q);}
  u64 total=0;
  for(i=0;i<8;i++)total+=v[i];
  g_ct[slot]=total;
  g_ci[slot]=v[3]+v[4];
 }
}
static u64 usage_permille(u64 ct,u64 ci,u64 pt,u64 pi){
 if(ct<=pt)return 0;
 u64 dt=ct-pt;
 u64 di=(ci>=pi)?ci-pi:0;
 if(di>dt)di=dt;
 return ((dt-di)*1000)/dt;
}

/* --------------------------------------------------------------- MEM --- */
static u64 g_mem_total,g_mem_avail,g_mem_free,g_swap_total,g_swap_free;
static u64 kbval(const char *p){p=skipspace(p);u64 x=0;int any=0;while(*p>='0'&&*p<='9'){x=x*10+(u64)(*p-'0');p++;any=1;}return any?x*1024:0;}
static void mem_sample(void){
 char b[8192];
 g_mem_total=g_mem_avail=g_mem_free=g_swap_total=g_swap_free=0;
 if(readfile("/proc/meminfo",b,sizeof(b))<=0)return;
 char *p=b,*line;
 while(nextline(&p,&line)){
  if(starts(line,"MemTotal:"))g_mem_total=kbval(line+9);
  else if(starts(line,"MemAvailable:"))g_mem_avail=kbval(line+13);
  else if(starts(line,"MemFree:"))g_mem_free=kbval(line+8);
  else if(starts(line,"SwapTotal:"))g_swap_total=kbval(line+10);
  else if(starts(line,"SwapFree:"))g_swap_free=kbval(line+9);
 }
}

/* --------------------------------------------------------------- NET --- */
#define MAXIF 8
static char g_ifn[MAXIF][16];
static u64 g_rx[MAXIF],g_tx[MAXIF];
static int g_ifc;
static void net_sample(void){
 char b[8192];
 g_ifc=0;
 if(readfile("/proc/net/dev",b,sizeof(b))<=0)return;
 char *p=b,*line;
 int hdr=0;
 while(nextline(&p,&line)){
  char *q=line;
  if(hdr<2){hdr++;continue;}
  q=(char*)skipspace(q);
  char *colon=q;
  while(*colon&&*colon!=':')colon++;
  if(!*colon)continue;
  int n=0;
  while(q<colon){if(n<15&&*q!=' ')g_ifn[g_ifc][n++]=*q;q++;}
  g_ifn[g_ifc][n]=0;
  if(n==0)continue;
  q=colon+1;
  u64 v[16];int vi=0;
  while(vi<16){q=(char*)skipspace(q);if(*q<'0'||*q>'9')break;v[vi++]=unum((const char**)&q);}
  if(vi<9)continue;
  g_rx[g_ifc]=v[0];
  g_tx[g_ifc]=v[8];
  if(++g_ifc>=MAXIF)break;
 }
}

/* -------------------------------------------------------------- TEMP --- */
static s64 temp_milli(void){
 static const char *const paths[3]={"/sys/class/thermal/thermal_zone0/temp","/sys/devices/virtual/thermal/thermal_zone0/temp","/sys/class/hwmon/hwmon0/temp1_input"};
 char b[64];
 int i;
 for(i=0;i<3;i++){
  if(readfile(paths[i],b,sizeof(b))>0){
   const char *p=skipspace(b);
   int neg=0;
   if(*p=='-'){neg=1;p++;}
   u64 x=unum(&p);
   if(x==0)continue;
   return neg?-(s64)x:(s64)x;
  }
 }
 return -1;
}

/* ------------------------------------------------------------- STATS --- */
static void stats_json(void){
 char b[4096];
 jl=0;
 cpu_sample();
 mem_sample();
 net_sample();
 s64 temp=temp_milli();
 s64 now=0;
 long tv[2]={0,0};
 if(sc2(113,0,(s64)tv)>=0)now=(s64)tv[0];

 jput("{\"ts\":");js64(now);

 jput(",\"uptime\":");
 if(readfile("/proc/uptime",b,sizeof(b))>0){
  const char *p=skipspace(b);
  u64 secs=unum(&p);
  ju(secs);
 }else ju(0);

 jput(",\"load\":[");
 if(readfile("/proc/loadavg",b,sizeof(b))>0){
  const char *p=skipspace(b);
  int i;
  for(i=0;i<3;i++){
   const char *start=p;
   while(*p&&*p!=' ')p++;
   if(i)jchr(',');
   {const char *s=start;while(s<p)jchr(*s++);}
   p=(const char*)skipspace(p);
  }
 }else jput("0,0,0");
 jput("]");

 jput(",\"host\":{");
 {
  struct{char f[6][65];}u;
  int i;
  for(i=0;i<6*65;i++)((char*)&u)[i]=0;
  if(sc1(160,(s64)&u)>=0){
   jput("\"node\":");jq(u.f[1]);
   jput(",\"kernel\":");jq(u.f[2]);
  }else{jput("\"node\":\"\",\"kernel\":\"\"");}
 }
 jput("}");

 jput(",\"cpu\":{\"cores\":");
 ju((u64)(g_cores+1));
 jput(",\"usage\":");
 jperm(usage_permille(g_ct[0],g_ci[0],p_ct[0],p_ci[0]));
 jput(",\"per\":[");
 {
  int i,first=1;
  for(i=1;i<=MAXCPU&&i<=g_cores+1;i++){
   if(!first)jchr(',');
   first=0;
   jperm(usage_permille(g_ct[i],g_ci[i],p_ct[i],p_ci[i]));
  }
 }
 jput("]}");
 {
  int i;
  for(i=0;i<=MAXCPU;i++){p_ct[i]=g_ct[i];p_ci[i]=g_ci[i];}
 }

 jput(",\"mem\":{\"total\":");
 ju(g_mem_total);
 jput(",\"free\":");
 ju(g_mem_free);
 jput(",\"available\":");
 ju(g_mem_avail);
 jput(",\"used\":");
 ju(g_mem_total>g_mem_avail?g_mem_total-g_mem_avail:0);
 jput(",\"usage\":");
 jperm(g_mem_total?((g_mem_total-(g_mem_avail?g_mem_avail:g_mem_free))*1000)/g_mem_total:0);
 jput("},\"swap\":{\"total\":");
 ju(g_swap_total);
 jput(",\"free\":");
 ju(g_swap_free);
 jput("}");

 jput(",\"temp\":");
 jmilli(temp);

 jput(",\"net\":[");
 {
  int i;
  for(i=0;i<g_ifc;i++){
   if(i)jchr(',');
   jput("{\"name\":");jq(g_ifn[i]);
   jput(",\"rx\":");ju(g_rx[i]);
   jput(",\"tx\":");ju(g_tx[i]);
   jchr('}');
  }
 }
 jput("]}");
 jbuf[jl]=0;
}
static void stats_response(s64 c,int head){
 stats_json();
 u64 n=(u64)jl;
 putsfd(c,"HTTP/1.1 200 OK\r\nContent-Type: application/json; charset=utf-8\r\nContent-Length: ");
 num(c,n);
 putsfd(c,"\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n\r\n");
 if(!head)sendall(c,jbuf,n);
}

static void handle(s64 c){char req[4096];s64 n=sc3(63,c,(s64)req,sizeof(req)-1);if(n<=0)return;req[n]=0;
 char *p=req;while(*p&&*p!=' ')p++;if(!*p){response(c,400,"Bad Request","bad request\n");return;}*p++=0;int head=eq(req,"HEAD");if(!head&&!eq(req,"GET")){response(c,405,"Method Not Allowed","only GET and HEAD are supported\n");return;}while(*p==' ')p++;char path[2048];int i=0;while(*p&&*p!=' '&&*p!='?'&&*p!='#'&&i<1900){if(*p=='\\'||*p=='%'){response(c,400,"Bad Request","encoded or backslash paths are not supported\n");return;}path[i++]=*p++;}path[i]=0;if(i==0||path[0]!='/'){response(c,400,"Bad Request","invalid path\n");return;}
 /* Reject traversal and control bytes. */
 for(int j=0;j<i;j++){if((unsigned char)path[j]<32){response(c,400,"Bad Request","invalid path\n");return;}if(path[j]=='.'&&path[j+1]=='.'&&(j==0||path[j-1]=='/')&&(path[j+2]=='/'||path[j+2]==0)){response(c,403,"Forbidden","path traversal denied\n");return;}}
 /* Live device statistics (read-only, /proc and /sys only). */
 if(eq(path,"/api/stats")||eq(path,"/api/stats/")){stats_response(c,head);return;}
 if(eq(path,"/")){const char idx[]="/index.html";for(int j=0;j<11;j++)path[i++]=idx[j];path[i]=0;}
 if(i>0&&path[i-1]=='/'){const char idx[]="index.html";for(int j=0;j<10;j++)path[i++]=idx[j];path[i]=0;}
 char full[2300];int k=0;for(;root[k];k++)full[k]=root[k];for(int j=0;j<i;j++)full[k++]=path[j];full[k]=0;
 s64 f=sc6(56,(s64)-100,(s64)full,0,0,0,0);if(f<0){response(c,404,"Not Found","not found\n");return;}s64 size=sc3(62,f,0,2);if(size<0||size>64L*1024L*1024L){sc1(57,f);response(c,413,"Payload Too Large","file too large\n");return;}
 putsfd(c,"HTTP/1.1 200 OK\r\nContent-Type: ");putsfd(c,mime(path));putsfd(c,"\r\nContent-Length: ");num(c,(u64)size);putsfd(c,"\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\nCache-Control: no-cache\r\n\r\n");
 if(!head){char buf[8192];s64 left=size;while(left>0){s64 want=left>(s64)sizeof(buf)?sizeof(buf):left;s64 r=sc3(63,f,(s64)buf,want);if(r<=0)break;if(sendall(c,buf,r)<=0)break;left-=r;}}
 sc1(57,f);
}
static int main(void){struct{u16 family;u16 port;u32 addr;unsigned char zero[8];}a={2,0x901f,0,{0}};s64 s=sc3(198,2,1,0);if(s<0){putsfd(2,"socket failed\n");return 1;}u32 one=1;sc6(208,s,1,2,(s64)&one,4,0);if(sc3(200,s,(s64)&a,sizeof(a))<0){putsfd(2,"bind failed: port 8080 is busy or unavailable\n");sc1(57,s);return 2;}if(sc3(201,s,32,0)<0){putsfd(2,"listen failed\n");sc1(57,s);return 3;}putsfd(1,"capsule-httpd: http://0.0.0.0:8080  root=/data/capsule/www  stats=/api/stats\n");for(;;){s64 c=sc3(202,s,0,0);if(c<0)continue;handle(c);sc1(57,c);}return 0;}
void _start(void){s64 r=main();sc1(93,r);for(;;){}}
