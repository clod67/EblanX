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
/* Таймауты на принятый сокет: иначе одно молчащее соединение (браузер любит
   открывать сокеты заранее) блокирует однопоточный сервер навсегда. */
static void sock_timeout(s64 c,s64 rsec,s64 ssec){
 s64 tv[2];
 tv[0]=rsec;tv[1]=0;
 sc6(208,c,1,20,(s64)tv,16,0); /* SO_RCVTIMEO */
 tv[0]=ssec;tv[1]=0;
 sc6(208,c,1,21,(s64)tv,16,0); /* SO_SNDTIMEO */
}

/* Сон в миллисекундах: nanosleep(2) = syscall 101 (asm-generic). */
static void sleep_ms(s64 ms){
 s64 ts[2];
 ts[0]=ms/1000;ts[1]=(ms%1000)*1000000;
 sc6(101,(s64)ts,0,0,0,0,0);
}

/* ------------------------------------------------------------------ кольцо ---
   Референс: github.com/ryysel/capsula-led. Устройство /dev/led_multi_ctrl,
   каналов обычно 39, каждый — 20 байт: trigger, delayed_ms, brightness, on, off.
   Каналы: 0,1,2 — верхний светодиод R,G,B; кольцо, пиксель p:
   3+3p зелёный, 4+3p красный, 5+3p синий. trigger=1 значит «горит по значению». */
#define LED_DEV "/dev/led_multi_ctrl"
#define LED_MAXCH 64
#define LED_REC 20
#define LED_SET20 0x40147a01UL /* _IOW('z',1,sizeof(struct led_ctrl_data)) */
#define LED_SETP  0x40087a01UL /* _IOW('z',1,sizeof(ptr)) — если прошивка ждёт так */
#define LED_GETN  0x80047a02UL /* _IOR('z',2,int) */

static int g_ledfd=-1;
static int g_ledn=0;
static int g_led_err=0;      /* errno от последней попытки открыть узел */
static int g_led_sysfs=0;    /* 1 = работаем через /sys/class/leds */
static unsigned char g_prev[LED_MAXCH];
static unsigned char g_led[LED_MAXCH*LED_REC];
static int g_mode=0;   /* 0 off, 1 solid, 2 rainbow, 3 breathe, 4 chase, 5 manual */
static int g_r=40,g_g=200,g_b=140;
static int g_bright=70;
static int g_speed=50;
static int g_top[3];
static unsigned char g_man[12][3];
static int g_phase=0;
static s64 g_next=0;

static s64 now_ms(void){s64 ts[2];ts[0]=0;ts[1]=0;sc3(113,1,(s64)ts,0);return ts[0]*1000+ts[1]/1000000;}

static void led_reset(void){
 for(int i=0;i<LED_MAXCH;i++){
  unsigned char *e=g_led+i*LED_REC;
  for(int k=0;k<LED_REC;k++)e[k]=0;
  *(u32*)e=1; /* TRIG_DEF_ON */
 }
}
static void led_ch(int ch,int v){
 if(ch<0||ch>=g_ledn||ch>=LED_MAXCH)return;
 if(v<0)v=0;
 if(v>255)v=255;
 unsigned char *e=g_led+(u32)ch*LED_REC;
 *(u32*)e=1;
 *(u32*)(e+8)=(u32)v;
}
/* Резервный путь: /sys/class/leds/ledN/brightness — на ревизиях, где
   /dev/led_multi_ctrl нет или ioctl не принят. */
static int g_apply_ret=0;    /* код возврата последнего ioctl */
static int g_apply_cmd=0;    /* какой командой сработало (0x40147a01 / 0x40087a01) */
static int g_via=0;          /* 0 auto, 1 только узел, 2 только sysfs */
static int g_apply_ok=0;
static void led_apply_try(void);
static int num_into(char *p,int v){
 char t[8];int j=0,i=0;
 if(v<=0){p[0]='0';return 1;}
 while(v){t[j++]=(char)('0'+v%10);v/=10;}
 while(j)p[i++]=t[--j];
 return i;
}
static void sysfs_path(char *out,int ch){
 const char *pre="/sys/class/leds/led";
 int k=0,j=0;
 while(pre[k]){out[k]=pre[k];k++;}
 k+=num_into(out+k,ch+1);
 while("/brightness"[j]){out[k++]="/brightness"[j++];}
 out[k]=0;
}
static int led_sysfs_probe(void){
 char p[80];
 sysfs_path(p,0);
 s64 fd=sc6(56,(s64)-100,(s64)p,1,0,0,0); /* O_WRONLY */
 if(fd<0)return -1;
 sc1(57,fd);
 g_ledn=39;
 return 0;
}
static int led_sysfs_apply(int force){
 if(!g_led_sysfs)return -1;
 int wrote=0;
 for(int ch=0;ch<g_ledn&&ch<LED_MAXCH;ch++){
  int v=(int)*(u32*)(g_led+(u32)ch*LED_REC+8);
  if(!force&&ch&&v==(int)g_prev[ch])continue;
  char p[80];
  sysfs_path(p,ch);
  s64 fd=sc6(56,(s64)-100,(s64)p,1|0x20000,0,0,0); /* O_WRONLY|O_NOFOLLOW */
  if(fd>=0){
   char b[4];
   int n=num_into(b,v);
   sc3(64,fd,(s64)b,n);
   sc1(57,fd);
   wrote=1;
  }
  g_prev[ch]=(unsigned char)v;
 }
 return wrote?0:-1;
}
static int led_sysfs_read(int ch){
 char p[80];
 sysfs_path(p,ch);
 s64 fd=sc6(56,(s64)-100,(s64)p,0x20000,0,0,0);
 if(fd<0)return -1;
 char b[10];
 s64 r=sc3(63,fd,(s64)b,9);
 sc1(57,fd);
 if(r<=0)return -1;
 int v=-1;
 for(int i=0;i<(int)r;i++){
  if(b[i]>='0'&&b[i]<='9')v=(v<0?0:v)*10+(b[i]-'0');
  else if(v>=0)break;
 }
 return v;
}
static void led_build(void);
/* Отправили кадр узлом, а sysfs показывает нули — значит ioctl проглотили
   вхолостую (так бывает: драйвер отвечает 0 и ничего не делает). Тогда дальше
   работаем файлами /sys/class/leds, там видно и результат. */
static void led_commit(int force){
 led_build();
 if(g_ledfd>=0&&g_via!=2){
  led_apply_try();
  if(g_via==0&&g_led_sysfs==0){
   int probe_ch=-1;
   for(int ch=0;ch<g_ledn&&ch<LED_MAXCH;ch++){
    int v=(int)*(u32*)(g_led+(u32)ch*LED_REC+8);
    if(v>0){probe_ch=ch;break;}
   }
   if(probe_ch>=0&&led_sysfs_probe()==0){
    g_led_sysfs=1;
    int got=led_sysfs_read(probe_ch);
    if(got>=0&&got==0){
     g_via=2;                       /* узел пустой — переключаемся на sysfs */
     led_sysfs_apply(1);
    }
   }
  }
  return;
 }
 led_sysfs_apply(force);
}

static int led_open(void){
 if(g_ledfd>=0)return 0;
 s64 f=sc6(56,(s64)-100,(s64)LED_DEV,2,0,0,0); /* O_RDWR */
 if(f<0){
  g_led_err=(int)f;
  if(led_sysfs_probe()==0)g_led_sysfs=1;
  return -1;
 }
 g_ledfd=(int)f;
 int n=0;
 if(sc3(29,f,(s64)LED_GETN,(s64)&n)>=0&&n>0&&n<=LED_MAXCH)g_ledn=n;
 if(g_ledn<=0)g_ledn=39;
 g_led_err=0;
 led_reset();
 return 0;
}
static int led_apply(void){
 if(g_ledfd<0)return -1;
 s64 r=sc3(29,g_ledfd,(s64)LED_SET20,(s64)g_led);
 if(r>=0){g_apply_ret=0;g_apply_cmd=(int)LED_SET20;g_apply_ok=1;return 0;}
 g_apply_ret=(int)r;g_apply_cmd=(int)LED_SET20;g_apply_ok=0;
 r=sc3(29,g_ledfd,(s64)LED_SETP,(s64)g_led);
 if(r>=0){g_apply_ret=0;g_apply_cmd=(int)LED_SETP;g_apply_ok=1;return 0;}
 g_apply_ret=(int)r;
 return -1;
}
static void led_apply_try(void){
 if(led_apply()==0){g_apply_ok=1;return;}
 g_apply_ok=0;
}
/* Пиксель для экрана: 0 — это 12 часов, по часовой стрелке. На железе 12 часов —
   это третий пиксель, поэтому сдвигаем на 3. */
static void led_ring(int u,int r,int g,int b){
 int p=(u+3)%12;
 led_ch(3+3*p,g);
 led_ch(4+3*p,r);
 led_ch(5+3*p,b);
}
static void led_top(int r,int g,int b){led_ch(0,r);led_ch(1,g);led_ch(2,b);}
static int bri(int v){int x=v*g_bright/100;return x<0?0:(x>255?255:x);}
static void hsv2rgb(int h,int *r,int *g,int *b){
 h=((h%360)+360)%360;
 int seg=h/60,f=h%60;
 int q=255*(60-f)/60,t=255*f/60;
 switch(seg){
  case 0:*r=255;*g=t;*b=0;break;
  case 1:*r=q;*g=255;*b=0;break;
  case 2:*r=0;*g=255;*b=t;break;
  case 3:*r=0;*g=q;*b=255;break;
  case 4:*r=t;*g=0;*b=255;break;
  default:*r=255;*g=0;*b=q;break;
 }
}
static int led_animating(void){return g_mode==2||g_mode==3||g_mode==4;}
static void led_build(void){
 led_reset();
 led_top(bri(g_top[0]),bri(g_top[1]),bri(g_top[2]));
 for(int u=0;u<12;u++){
  int r=0,g=0,b=0;
  if(g_mode==1){r=g_r;g=g_g;b=g_b;}
  else if(g_mode==2){hsv2rgb(g_phase+u*30,&r,&g,&b);}
  else if(g_mode==3){
   int k=g_phase%200;
   if(k>100)k=200-k;
   r=g_r*k/100;g=g_g*k/100;b=g_b*k/100;
  }else if(g_mode==4){
   int d=(u-(g_phase%12)+12)%12;
   int lvl=d==0?100:(d==1?45:(d==2?18:0));
   r=g_r*lvl/100;g=g_g*lvl/100;b=g_b*lvl/100;
  }else if(g_mode==5){r=g_man[u][0];g=g_man[u][1];b=g_man[u][2];}
  led_ring(u,bri(r),bri(g),bri(b));
 }
}
static int led_step_ms(void){
 int step=400-(g_speed*36)/10; /* speed 1 -> ~400 мс, 100 -> 40 мс */
 if(step<40)step=40;
 return step;
}
static void led_push(void){
 if(led_open()!=0&&!g_led_sysfs)return;
 led_commit(1);
 g_next=now_ms()+led_step_ms();
}
static void led_tick(void){
 if(g_ledfd<0&&!g_led_sysfs)return;
 if(g_mode==0)return;
 s64 t=now_ms();
 if(t<g_next)return;
 if(led_animating()){
  g_phase=(g_phase+(g_speed/10)+1)%600000;
  led_commit(0);
  g_next=t+led_step_ms();
 }else{
  /* Держим кадр: Маруся перерисовывает кольцо в простое, иначе наши цвета
     гаснут через мгновение после запроса. */
  led_commit(1);
  g_next=t+400;
 }
}

/* Готовность сокетов через ppoll(2): сервер не должен блокироваться на соединении,
   в котором браузер ещё ничего не прислал (он открывает сокеты заранее). */
struct pfd { int fd; short events; short revents; };
#define PFD_IN 1

static int wait_ready(struct pfd *fds,int n,int timeout_ms){
 s64 ts[2];
 ts[0]=(s64)(timeout_ms/1000);
 ts[1]=(s64)(timeout_ms%1000)*1000000;
 return (int)sc6(73,(s64)fds,n,(s64)ts,0,0,0);
}

static void response(s64 c,int code,const char*reason,const char*body){u64 n=slen(body);putsfd(c,"HTTP/1.1 ");num(c,code);putsfd(c," ");putsfd(c,reason);putsfd(c,"\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Length: ");num(c,n);putsfd(c,"\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\n\r\n");sendall(c,body,n);}

/* ---------------------------------------------------------------- JSON --- */
#define JBUF 24576
static char jbuf[JBUF];
static int jl;
static void jput(const char *s){while(*s&&jl<JBUF-1)jbuf[jl++]=*s++;}
static void jchr(char ch){if(jl<JBUF-1)jbuf[jl++]=ch;}
static void jqe(const char *s){while(*s){unsigned char ch=(unsigned char)*s++;if(ch=='"'||ch=='\\'){jchr('\\');jchr((char)ch);}else if(ch<32||ch>126)jchr('?');else jchr((char)ch);}}
static void jq(const char *s){jchr('"');jqe(s);jchr('"');}
/* То же, но UTF-8 проходит как есть: для своих сообщений, чтобы русский текст не превращался в "???" */
static void jqu(const char *s){jchr('"');while(*s){unsigned char ch=(unsigned char)*s++;if(ch=='"'||ch=='\\'){jchr('\\');jchr((char)ch);}else if(ch<32)jchr('?');else jchr((char)ch);}jchr('"');}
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

/* ------------------------------------------------------- файловый API --- */
#define FS_ROOT "/"
#define TOKEN_PATH "/data/capsule/auth.token"
#define HDR_MAX 8192
#define BODY_MAX (32L*1024L*1024L)
#define MAXCONN 16

static char g_token[80];
static char fullbuf[1200];

static void load_token(void){
 char b[256];
 g_token[0]=0;
 if(readfile(TOKEN_PATH,b,sizeof(b))<=0)return;
 int i=0;
 while(i<79&&b[i]&&b[i]!='\n'&&b[i]!='\r'&&b[i]!=' '&&b[i]!='\t'){g_token[i]=b[i];i++;}
 g_token[i]=0;
}
static int hexv(char c){
 if(c>='0'&&c<='9')return c-'0';
 if(c>='a'&&c<='f')return c-'a'+10;
 if(c>='A'&&c<='F')return c-'A'+10;
 return -1;
}
static int urldecode(const char *s,char *out,int cap){
 int i=0;
 while(*s){
  char c=*s++;
  if(c=='%'){int h=hexv(s[0]),l=hexv(s[1]);if(h<0||l<0)return -1;c=(char)(h*16+l);s+=2;}
  else if(c=='+')c=' ';
  if(i>=cap-1)return -1;
  out[i++]=c;
 }
 out[i]=0;
 return i;
}
/* Путь в песочнице: абсолютный, без "..", ".", обратных слешей и управляющих байт. */
static int path_ok(const char *p){
 if(!p||p[0]!='/')return 0;
 int len=0;
 for(int i=0;p[i];i++){
  unsigned char ch=(unsigned char)p[i];
  if(ch<32||ch=='\\')return 0;
  len++;
 }
 if(len>500)return 0;
 int i=0;
 while(p[i]){
  while(p[i]=='/')i++;
  int st=i;
  while(p[i]&&p[i]!='/')i++;
  int n=i-st;
  if(n==0)break;
  if(n==1&&p[st]=='.')return 0;
  if(n==2&&p[st]=='.'&&p[st+1]=='.')return 0;
 }
 return 1;
}
static void joinpath(char *out,const char *rel){
 int k=0;const char *r=FS_ROOT;
 while(r[k]&&k<900){out[k]=r[k];k++;}
 if(k>0&&out[k-1]=='/'&&rel[0]=='/')rel++; /* не плодим // */
 int j=0;
 while(rel[j]&&k<1100){out[k++]=rel[j++];}
 while(k>1&&out[k-1]=='/')k--; /* хвостовой слеш ядру не нужен */
 out[k]=0;
}
static const char *name_of(const char *rel){
 const char *n=rel;
 for(const char *p=rel;*p;p++)if(*p=='/')n=p+1;
 return n;
}
static int param(const char *q,const char *name,char *out,int cap){
 int nl=0;
 while(name[nl])nl++;
 while(q&&*q){
  const char *st=q;
  while(*q&&*q!='&')q++;
  int n=(int)(q-st);
  if(n>nl&&st[nl]=='='){
   int same=1;
   for(int i=0;i<nl;i++)if(st[i]!=name[i]){same=0;break;}
   if(same){
    char raw[700];
    int m=n-nl-1;
    if(m>699)m=699;
    for(int i=0;i<m;i++)raw[i]=st[nl+1+i];
    raw[m]=0;
    return urldecode(raw,out,cap);
   }
  }
  if(*q=='&')q++;
 }
 return -1;
}
static const char *find_ci(const char *hay,const char *needle){
 int nl=0;
 while(needle[nl])nl++;
 for(const char *p=hay;*p;p++){
  int i=0;
  while(i<nl){
   char a=p[i];
   if(!a)break;
   if(a>='A'&&a<='Z')a=(char)(a+32);
   char b=needle[i];
   if(b>='A'&&b<='Z')b=(char)(b+32);
   if(a!=b)break;
   i++;
  }
  if(i==nl)return p;
 }
 return 0;
}
/* Токен из заголовка X-Capsule-Token или из ?t=... */
static int authed(const char *hdr,const char *tp){
 if(!g_token[0])return 0;
 const char *v=tp;
 if(!v){
  const char *p=find_ci(hdr,"capsule-token:");
  if(!p)return 0;
  p+=14;
  while(*p==' '||*p=='\t')p++;
  v=p;
 }
 int i=0;
 while(g_token[i]){
  if(v[i]!=g_token[i])return 0;
  i++;
 }
 char e=v[i];
 return e==0||e=='\r'||e=='\n'||e=='\t'||e==' '||e=='&';
}
static void send_json_body(s64 c,int code,const char*reason,u64 n,int head){
 putsfd(c,"HTTP/1.1 ");
 num(c,(u64)code);
 putsfd(c," ");
 putsfd(c,reason);
 putsfd(c,"\r\nContent-Type: application/json; charset=utf-8\r\nContent-Length: ");
 num(c,n);
 putsfd(c,"\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n\r\n");
 if(!head)sendall(c,jbuf,n);
}
static void jerr(s64 c,int code,const char*reason,const char*msg,int head){
 jl=0;jput("{\"error\":");jqu(msg);jput("}");jbuf[jl]=0;
 send_json_body(c,code,reason,(u64)jl,head);
}
static void jok(s64 c,int head){
 jl=0;jput("{\"ok\":true}");jbuf[jl]=0;
 send_json_body(c,200,"OK",(u64)jl,head);
}

static void fs_list(s64 c,const char *rel,int head){
 joinpath(fullbuf,rel);
 /* Без O_DIRECTORY: ядро капсулы отбивает его с EINVAL(-22). Каталог открывается
    обычным O_RDONLY, а что это каталог, видно по первому getdents64. */
 s64 fd=sc6(56,(s64)-100,(s64)fullbuf,0x20000,0,0,0); /* O_RDONLY|O_NOFOLLOW */
 int e1=0,e2=0;
 if(fd<0){
  e1=(int)fd;
  fd=sc6(56,(s64)-100,(s64)fullbuf,0,0,0,0); /* без O_NOFOLLOW */
  if(fd<0)e2=(int)fd;
 }
 if(fd<0){
  jl=0;jput("{\"error\":\"");jput("open failed: errno ");
  js64(e1);jput("/");js64(e2);jput(", path ");
  jqe(fullbuf);jput("\"}");jbuf[jl]=0;
  send_json_body(c,404,"Not Found",(u64)jl,head);
  return;
 }
 jl=0;
 jput("{\"path\":");jq(rel);jput(",\"entries\":[");
 char db[4096];
 s64 r=sc3(61,fd,(s64)db,sizeof(db));
 if(r<0){
  sc1(57,fd);
  jl=0;jput("{\"error\":\"");jput("не каталог: getdents errno ");js64(r);jput(", path ");
  jqe(fullbuf);jput("\"}");jbuf[jl]=0;
  send_json_body(c,404,"Not Found",(u64)jl,head);
  return;
 }
 int first=1,truncated=0;
 for(;;){
  if(r<=0)break;
  for(s64 off=0;off<r;){
   unsigned char *e=(unsigned char*)(db+off);
   unsigned short reclen=(unsigned short)(e[16]|(e[17]<<8));
   unsigned char type=e[18];
   char *nm=(char*)(e+19);
   if(reclen==0)break;
   off+=reclen;
   if(eq(nm,".")||eq(nm,".."))continue;
   if(jl>JBUF-400){truncated=1;break;}
   char sub[1200];
   joinpath(sub,rel);
   int k=0;
   while(sub[k])k++;
   if(k>0&&sub[k-1]!='/')sub[k++]='/';
   int j=0;
   while(nm[j]&&k<1150)sub[k++]=nm[j++];
   sub[k]=0;
   char st[160];
   for(int i2=0;i2<160;i2++)st[i2]=0;
   u64 sz=0,mode=0;
   if(sc6(79,(s64)-100,(s64)sub,(s64)st,0,0,0)>=0){
    mode=(u64)(*(unsigned int*)(st+16));
    sz=*(u64*)(st+48);
   }
   int isdir=((mode&0xF000)==0x4000)||(type==4);
   if(!first)jchr(',');
   first=0;
   jput("{\"name\":");jq(nm);
   jput(",\"dir\":");
   jput(isdir?"true":"false");
   jput(",\"mode\":\"");
   {
    u64 pm=mode&07777;char ob[12];int oi=0;
    if(!pm)ob[oi++]='0';
    while(pm&&oi<11){ob[oi++]=(char)('0'+(pm&7));pm>>=3;}
    while(oi)jchr(ob[--oi]);
   }
   jchr('"');
   jput(",\"size\":");ju(isdir?0:sz);
   jchr('}');
  }
  if(truncated)break;
  r=sc3(61,fd,(s64)db,sizeof(db));
 }
 sc1(57,fd);
 jput("],\"truncated\":");
 jput(truncated?"true":"false");
 jchr('}');
 jbuf[jl]=0;
 send_json_body(c,200,"OK",(u64)jl,head);
}

static void fs_get(s64 c,const char *rel,int head){
 joinpath(fullbuf,rel);
 /* Папку не отдаём файлом: иначе 0 байт с чужим Content-Length. O_DIRECTORY не
    используем — ядро капсулы отбивает его с EINVAL. */
 {
  char st[160];
  for(int i2=0;i2<160;i2++)st[i2]=0;
  if(sc6(79,(s64)-100,(s64)fullbuf,(s64)st,0,0,0)>=0){
   u64 m=(u64)(*(unsigned int*)(st+16));
   if((m&0xF000)==0x4000){
    jerr(c,404,"Not Found","это папка: её листают, а не качают",head);
    return;
   }
  }
 }
 s64 fd=sc6(56,(s64)-100,(s64)fullbuf,0x20000,0,0,0); /* O_RDONLY|O_NOFOLLOW */
 if(fd<0){fd=sc6(56,(s64)-100,(s64)fullbuf,0,0,0,0);}
 if(fd<0){
  jl=0;jput("{\"error\":\"");jput("open failed: errno ");js64(fd);jput(", path ");jqe(fullbuf);jput("\"}");jbuf[jl]=0;
  send_json_body(c,404,"Not Found",(u64)jl,head);
  return;
 }
 s64 size=sc3(62,fd,0,2);
 if(size<0||size>64L*1024L*1024L){sc1(57,fd);jerr(c,413,"Payload Too Large","слишком большой файл",head);return;}
 sc3(62,fd,0,0); /* обратно в начало после замера размера */
 putsfd(c,"HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Disposition: attachment; filename=\"");
 {
  const char *p=name_of(rel);
  while(*p){char ch=*p++;if(ch=='"'||ch=='\\'||ch<32||ch>126)continue;sendall(c,&ch,1);}
 }
 putsfd(c,"\"\r\nContent-Length: ");
 num(c,(u64)size);
 putsfd(c,"\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\nCache-Control: no-store\r\n\r\n");
 if(!head){
  char buf[8192];
  s64 left=size;
  while(left>0){
   s64 want=left>(s64)sizeof(buf)?(s64)sizeof(buf):left;
   s64 r=sc3(63,fd,(s64)buf,want);
   if(r<=0)break;
   if(sendall(c,buf,r)<=0)break;
   left-=r;
  }
 }
 sc1(57,fd);
}

static void fs_put(s64 c,const char *rel,const char *pre,s64 prelen,s64 total,int head){
 joinpath(fullbuf,rel);
 s64 fd=sc6(56,(s64)-100,(s64)fullbuf,0x241|0x20000,0644,0,0); /* WRONLY|CREAT|TRUNC|NOFOLLOW */
 if(fd<0){jerr(c,500,"Internal Server Error","не могу открыть на запись",head);return;}
 s64 written=0;
 int bad=0;
 if(prelen>0){
  if(sc3(64,fd,(s64)pre,prelen)!=prelen)bad=1;
  else written=prelen;
 }
 sock_timeout(c,10,10); /* на тело запроса даём больше времени */
 char chunk[8192];
 while(!bad&&written<total){
  s64 want=total-written>(s64)sizeof(chunk)?(s64)sizeof(chunk):total-written;
  s64 r=sc3(63,c,(s64)chunk,want);
  if(r<=0){bad=1;break;}
  if(sc3(64,fd,(s64)chunk,r)!=r){bad=1;break;}
  written+=r;
 }
 sc1(57,fd);
 if(bad){jerr(c,500,"Internal Server Error","запись оборвалась",head);return;}
 jl=0;jput("{\"ok\":true,\"size\":");ju((u64)written);jput("}");jbuf[jl]=0;
 send_json_body(c,200,"OK",(u64)jl,head);
}

static void fs_rm(s64 c,const char *rel,int head){
 if(eq(rel,"/")){jerr(c,400,"Bad Request","корень не удаляю",head);return;}
 joinpath(fullbuf,rel);
 if(sc6(35,(s64)-100,(s64)fullbuf,0,0,0,0)>=0){jok(c,head);return;}
 if(sc6(35,(s64)-100,(s64)fullbuf,0x200,0,0,0)>=0){jok(c,head);return;}
 jerr(c,500,"Internal Server Error","не удалилось: нет файла или папка не пустая",head);
}

static void fs_mkdir(s64 c,const char *rel,int head){
 if(eq(rel,"/")){jerr(c,400,"Bad Request","корень уже есть",head);return;}
 joinpath(fullbuf,rel);
 if(sc6(34,(s64)-100,(s64)fullbuf,0755,0,0,0)>=0){jok(c,head);return;}
 jerr(c,500,"Internal Server Error","не создалось: уже существует?",head);
}

/* Права: fchmodat(AT_FDCWD, path, mode, 0) = aarch64 syscall 53. */
static void fs_chmod(s64 c,const char *rel,u64 mode,int head){ joinpath(fullbuf,rel);
 if(sc6(53,(s64)-100,(s64)fullbuf,(s64)mode,0,0,0)>=0){jok(c,head);return;}
 jerr(c,500,"Internal Server Error","права не поменялись",head);
}

/* ----------------------------------------------------------- API кольца --- */
static int pnum(const char *q,const char *name,int *out,int lo,int hi){
 char b[16];
 if(param(q,name,b,sizeof(b))<0)return 0;
 int v=0,i=0,any=0;
 if(b[0]=='-'){v=0;i=1;}
 for(;b[i];i++){
  if(b[i]<'0'||b[i]>'9')return 0;
  v=v*10+(b[i]-'0');
  any=1;
  if(v>100000)v=100000;
 }
 if(!any)return 0;
 if(v<lo)v=lo;
 if(v>hi)v=hi;
 *out=v;
 return 1;
}
/* Чтение обратно из /sys/class/leds: видно, приняло ли железо наши значения. */
static void jreadback(int max){
 jchr('[');
 for(int i=0;i<max&&i<LED_MAXCH;i++){
  char p[80];
  sysfs_path(p,i);
  s64 fd=sc6(56,(s64)-100,(s64)p,0x20000,0,0,0);
  int v=-1;
  if(fd>=0){
   char b[10];
   s64 r=sc3(63,fd,(s64)b,9);
   if(r>0){
    b[r]=0;
    for(int j=0;j<(int)r;j++){
     if(b[j]>='0'&&b[j]<='9')v=(v<0?0:v)*10+(b[j]-'0');
     else if(v>=0)break;
    }
   }
   sc1(57,fd);
  }
  if(i)jchr(',');
  js64(v);
 }
 jchr(']');
}
/* Диагностика: что вообще есть на устройстве. */
static void jdir(const char *path,const char *prefix,int max){
 s64 fd=sc6(56,(s64)-100,(s64)path,0x20000,0,0,0);
 if(fd<0)fd=sc6(56,(s64)-100,(s64)path,0,0,0,0);
 jchr('[');
 if(fd>=0){
  char db[4096];
  int cnt=0;
  s64 r=sc3(61,fd,(s64)db,sizeof(db));
  while(r>0&&cnt<max){
   for(s64 off=0;off<r&&cnt<max;){
    unsigned char *e=(unsigned char*)(db+off);
    unsigned short reclen=(unsigned short)(e[16]|(e[17]<<8));
    char *nm=(char*)(e+19);
    if(reclen==0)break;
    off+=reclen;
    if(eq(nm,".")||eq(nm,".."))continue;
    if(*prefix&&!starts(nm,prefix))continue;
    if(cnt)jchr(',');
    jq(nm);
    cnt++;
   }
   r=sc3(61,fd,(s64)db,sizeof(db));
  }
  sc1(57,fd);
 }
 jchr(']');
}
static void led_state_json(void){
 led_open(); /* заодно заполняет available/via/leds и держит канал открытым */
 jl=0;
 jput("{\"available\":");jput((g_ledfd>=0||g_led_sysfs)?"true":"false");
 jput(",\"force\":");ju((u64)g_via);
 jput(",\"via\":");jput((g_via!=2&&g_ledfd>=0)?"\"dev\"":(g_led_sysfs?"\"sysfs\"":"null"));
 jput(",\"leds\":");ju(g_ledfd>=0?(u64)g_ledn:0);
 jput(",\"dev_errno\":");js64(g_led_err);
 jput(",\"mode\":");ju((u64)g_mode);
 jput(",\"r\":");ju((u64)g_r);jput(",\"g\":");ju((u64)g_g);jput(",\"b\":");ju((u64)g_b);
 jput(",\"bright\":");ju((u64)g_bright);
 jput(",\"speed\":");ju((u64)g_speed);
 jput(",\"top\":[");ju((u64)g_top[0]);jchr(',');ju((u64)g_top[1]);jchr(',');ju((u64)g_top[2]);jchr(']');
 jput(",\"pixels\":[");
 for(int u=0;u<12;u++){
  if(u)jchr(',');
  jchr('[');ju((u64)g_man[u][0]);jchr(',');ju((u64)g_man[u][1]);jchr(',');ju((u64)g_man[u][2]);jchr(']');
 }
 jput("],\"probe\":{");
 jput("\"dev\":\"");jput(LED_DEV);jput("\",\"devs\":");jdir("/dev","led",8);
 jput(",\"sysfs\":");jdir("/sys/class/leds","",40);
 jput("},\"apply\":{\"cmd\":");ju((u64)(u32)g_apply_cmd);
 jput(",\"ret\":");js64(g_apply_ret);
 jput(",\"ok\":");jput(g_apply_ok?"true":"false");
 jput("},\"readback\":");jreadback(39);
 jput("}");
}
static void led_post(s64 c,const char *q,int head){
 if(led_open()!=0&&!g_led_sysfs){
  jl=0;jput("{\"error\":\"");jput("кольцо недоступно: /dev/led_multi_ctrl errno ");js64(g_led_err);
  jput(" и /sys/class/leds/led1/brightness не открылся\"}");jbuf[jl]=0;
  send_json_body(c,503,"Service Unavailable",(u64)jl,head);
  return;
 }
 char mb[16];
 char vb2[10];
 if(param(q,"path",vb2,sizeof(vb2))>=0){
  if(eq(vb2,"dev"))g_via=1;
  else if(eq(vb2,"sysfs"))g_via=2;
  else if(eq(vb2,"auto"))g_via=0;
  else {jerr(c,400,"Bad Request","path: auto|dev|sysfs",head);return;}
  if(g_via==2){
   if(led_sysfs_probe()!=0){
    jerr(c,503,"Service Unavailable","/sys/class/leds/led1/brightness не открывается на запись",head);
    return;
   }
   g_led_sysfs=1;
   led_build();
   led_sysfs_apply(1);
  }
 }
 int r=0,g=0,b=0,p=0;
 int has_r=pnum(q,"r",&r,0,255);
 int has_g=pnum(q,"g",&g,0,255);
 int has_b=pnum(q,"b",&b,0,255);
 int has_p=pnum(q,"p",&p,0,11);
 pnum(q,"bright",&g_bright,1,100);
 pnum(q,"speed",&g_speed,1,100);
 int top_only=0;
 if(param(q,"mode",mb,sizeof(mb))>=0){
  if(eq(mb,"off")){g_mode=0;g_top[0]=g_top[1]=g_top[2]=0;}
  else if(eq(mb,"solid"))g_mode=1;
  else if(eq(mb,"rainbow"))g_mode=2;
  else if(eq(mb,"breathe"))g_mode=3;
  else if(eq(mb,"chase"))g_mode=4;
  else if(eq(mb,"manual"))g_mode=5;
  else if(eq(mb,"top"))top_only=1;
  else {jerr(c,400,"Bad Request","mode: off|solid|rainbow|breathe|chase|manual|top",head);return;}
 }
 if(top_only){
  if(has_r)g_top[0]=r;
  if(has_g)g_top[1]=g;
  if(has_b)g_top[2]=b;
 }else if(g_mode==5&&has_p){
  if(has_r)g_man[p][0]=r;
  if(has_g)g_man[p][1]=g;
  if(has_b)g_man[p][2]=b;
 }else{
  if(has_r)g_r=r;
  if(has_g)g_g=g;
  if(has_b)g_b=b;
 }
 g_phase=0;
 led_push();
 led_state_json();
 send_json_body(c,200,"OK",(u64)jl,head);
}

/* ------------------------------------------------------------- роутер --- */
static void handle(s64 c){
 char hdr[HDR_MAX+4];
 s64 got=0,hend=-1;
 while(got<HDR_MAX){
  s64 r=sc3(63,c,(s64)(hdr+got),HDR_MAX-got);
  if(r<=0)break;
  got+=r;
  hdr[got]=0;
  s64 from=got-r-3;
  if(from<0)from=0;
  for(s64 i=from;i+3<got;i++){
   if(hdr[i]=='\r'&&hdr[i+1]=='\n'&&hdr[i+2]=='\r'&&hdr[i+3]=='\n'){hend=i+4;break;}
  }
  if(hend>=0)break;
 }
 hdr[got]=0;
 if(got<=0)return;
 if(hend<0){response(c,400,"Bad Request","заголовки не влезли или запрос оборван\n");return;}

 char *p=hdr;
 while(*p&&*p!=' '&&p-hdr<16)p++;
 if(!*p){response(c,400,"Bad Request","bad request\n");return;}
 *p++=0;
 int head=eq(hdr,"HEAD");
 int get=eq(hdr,"GET");
 int put=eq(hdr,"PUT");
 int post=eq(hdr,"POST");
 if(!(head||get||put||post)){response(c,405,"Method Not Allowed","GET/HEAD/PUT/POST\n");return;}
 while(*p==' ')p++;
 char path[1024];
 int i=0;
 while(*p&&*p!=' '&&i<1000)path[i++]=*p++;
 path[i]=0;
 char *q=0;
 for(int j=0;j<i;j++)if(path[j]=='?'){path[j]=0;q=path+j+1;break;}
 if(path[0]!='/'){response(c,400,"Bad Request","invalid path\n");return;}

 /* Заголовки начинаются после строки запроса: строка запроса обнулена выше,
    поэтому искать их от начала буфера нельзя. */
 char *hs=p;
 while(*hs&&*hs!='\n')hs++;
 if(*hs=='\n')hs++;

 s64 clen=0;
 {
  const char *h=find_ci(hs,"content-length:");
  if(h){h+=15;h=(const char*)skipspace(h);clen=(s64)unum(&h);}
 }
 if(clen>BODY_MAX){response(c,413,"Payload Too Large","тело больше 32 МиБ\n");return;}
 s64 prelen=got-hend;

 if(eq(path,"/api/stats")){stats_response(c,head);return;}

 if(starts(path,"/api/")){
  char rel[600];
  char tp[128];
  int havt=0;
  if(q&&param(q,"t",tp,sizeof(tp))>=0)havt=1;
  if(!authed(hs,havt?tp:0)){
   if(!g_token[0])jerr(c,503,"Service Unavailable","нет /data/capsule/auth.token — файловый API выключен",head);
   else jerr(c,401,"Unauthorized","нужен токен из /data/capsule/auth.token",head);
   return;
  }
  if(eq(path,"/api/fs")||eq(path,"/api/fs/")){
   if(param(q,"path",rel,sizeof(rel))<0){rel[0]='/';rel[1]=0;}
   if(!path_ok(rel)){jerr(c,400,"Bad Request","плохой путь",head);return;}
   fs_list(c,rel,head);
   return;
  }
  if(eq(path,"/api/file")||eq(path,"/api/file/")){
   if(get||head){
    if(param(q,"path",rel,sizeof(rel))<0){jerr(c,400,"Bad Request","нужен path",head);return;}
    if(!path_ok(rel)){jerr(c,400,"Bad Request","плохой путь",head);return;}
    fs_get(c,rel,head);
    return;
   }
   if(param(q,"path",rel,sizeof(rel))<0){jerr(c,400,"Bad Request","нужен path",head);return;}
   if(!path_ok(rel)){jerr(c,400,"Bad Request","плохой путь",head);return;}
   if(prelen>clen)prelen=clen;
   fs_put(c,rel,hdr+hend,prelen,clen,head);
   return;
  }
  if(eq(path,"/api/rm")){
   if(param(q,"path",rel,sizeof(rel))<0){jerr(c,400,"Bad Request","нужен path",head);return;}
   if(!path_ok(rel)){jerr(c,400,"Bad Request","плохой путь",head);return;}
   fs_rm(c,rel,head);
   return;
  }
  if(eq(path,"/api/mkdir")){
   if(param(q,"path",rel,sizeof(rel))<0){jerr(c,400,"Bad Request","нужен path",head);return;}
   if(!path_ok(rel)){jerr(c,400,"Bad Request","плохой путь",head);return;}
   fs_mkdir(c,rel,head);
   return;
  }
  if(eq(path,"/api/chmod")){
   char mb[16];
   if(param(q,"path",rel,sizeof(rel))<0){jerr(c,400,"Bad Request","нужен path",head);return;}
   if(!path_ok(rel)){jerr(c,400,"Bad Request","плохой путь",head);return;}
   if(param(q,"mode",mb,sizeof(mb))<0){jerr(c,400,"Bad Request","нужен mode, например 755",head);return;}
   u64 mode=0;
   int mi=0;
   for(;mb[mi];mi++){
    if(mb[mi]<'0'||mb[mi]>'7'){jerr(c,400,"Bad Request","mode — восьмеричное, например 755",head);return;}
    mode=mode*8+(u64)(mb[mi]-'0');
    if(mi>5){jerr(c,400,"Bad Request","mode слишком длинный",head);return;}
   }
   if(mi==0||mode>07777){jerr(c,400,"Bad Request","mode от 0 до 7777",head);return;}
   fs_chmod(c,rel,mode,head);
   return;
  }
  if(eq(path,"/api/led")){
   if(get||head){led_state_json();send_json_body(c,200,"OK",(u64)jl,head);return;}
   led_post(c,q,head);
   return;
  }
  jerr(c,404,"Not Found","нет такого api",head);
  return;
 }

 /* Статика: без %-encoded, без обхода путей. */
 for(int j=0;j<i;j++){
  if((unsigned char)path[j]<32||path[j]=='\\'||path[j]=='%'){response(c,400,"Bad Request","invalid path\n");return;}
  if(path[j]=='.'&&path[j+1]=='.'&&(j==0||path[j-1]=='/')&&(path[j+2]=='/'||path[j+2]==0)){response(c,403,"Forbidden","path traversal denied\n");return;}
 }
 if(eq(path,"/")){const char idx[]="/index.html";for(int j=0;j<11;j++)path[i++]=idx[j];path[i]=0;}
 if(i>0&&path[i-1]=='/'){const char idx[]="index.html";for(int j=0;j<10;j++)path[i++]=idx[j];path[i]=0;}
 char full[2300];
 int k=0;
 for(;root[k];k++)full[k]=root[k];
 for(int j=0;j<i;j++)full[k++]=path[j];
 full[k]=0;
 s64 f=sc6(56,(s64)-100,(s64)full,0x20000,0,0,0);
 if(f<0){response(c,404,"Not Found","not found\n");return;}
 s64 size=sc3(62,f,0,2);
 if(size<0||size>64L*1024L*1024L){sc1(57,f);response(c,413,"Payload Too Large","file too large\n");return;}
 sc3(62,f,0,0); /* lseek(SEEK_END) оставил позицию в конце — возвращаемся в начало */
 putsfd(c,"HTTP/1.1 200 OK\r\nContent-Type: ");
 putsfd(c,mime(path));
 putsfd(c,"\r\nContent-Length: ");
 num(c,(u64)size);
 putsfd(c,"\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\nCache-Control: no-cache\r\n\r\n");
 if(!head){
  char buf[8192];
  s64 left=size;
  while(left>0){
   s64 want=left>(s64)sizeof(buf)?(s64)sizeof(buf):left;
   s64 r=sc3(63,f,(s64)buf,want);
   if(r<=0)break;
   if(sendall(c,buf,r)<=0)break;
   left-=r;
  }
 }
 sc1(57,f);
}

static int main(void){
 load_token();
 struct{u16 family;u16 port;u32 addr;unsigned char zero[8];}a={2,0x901f,0,{0}};
 s64 s=sc3(198,2,1,0);
 if(s<0){putsfd(2,"socket failed\n");return 1;}
 u32 one=1;
 sc6(208,s,1,2,(s64)&one,4,0);
 { /* Порт мог секунду назад держать прошлый экземпляр — пробуем ещё. */
  int bound=-1;
  for(int i=0;i<12;i++){
   bound=sc3(200,s,(s64)&a,sizeof(a));
   if(bound>=0)break;
   sleep_ms(250);
  }
  if(bound<0){putsfd(2,"bind failed: port 8080 is busy or unavailable\n");sc1(57,s);return 2;}
 }
 if(sc3(201,s,32,0)<0){putsfd(2,"listen failed\n");sc1(57,s);return 3;}
 putsfd(1,"capsule-httpd: http://0.0.0.0:8080  root=/data/capsule/www  stats=/api/stats  files=/files.html\n");
 putsfd(1,g_token[0]?"capsule-httpd: файловый API включён (токен из /data/capsule/auth.token)\n"
                    :"capsule-httpd: нет auth.token -> файловый API отвечает 503\n");
 /* Один цикл на всех: слушающий сокет плюс до MAXCONN принятых. Обслуживаем только
    те, где уже есть данные; молчащие закрываем по возрасту (~3 c). */
 struct pfd pf[1+MAXCONN];
 struct conn { int fd; int age; int ready; };
 struct conn cn[MAXCONN];
 int nc=0;
 for(;;){
  int n=0;
  pf[n].fd=(int)s;pf[n].events=PFD_IN;pf[n].revents=0;n++;
  for(int i=0;i<nc;i++){pf[n].fd=cn[i].fd;pf[n].events=PFD_IN;pf[n].revents=0;n++;}
  int npoll=nc;
  int r=wait_ready(pf,n,led_animating()?60:200);
  led_tick();
  /* revents снимаем только для тех, кого реально опрашивали */
  for(int i=0;i<npoll;i++)cn[i].ready=(r>0&&(pf[1+i].revents&PFD_IN))?1:0;
  if(r>0&&(pf[0].revents&PFD_IN)){
   s64 c=sc3(202,s,0,0);
   if(c>=0){
    if(nc>=MAXCONN){
     int worst=0;
     for(int i=1;i<nc;i++)if(cn[i].age<cn[worst].age)worst=i;
     sc1(57,cn[worst].fd);
     cn[worst]=cn[nc-1];nc--;
    }
    cn[nc].fd=(int)c;cn[nc].age=0;cn[nc].ready=0;nc++;
   }
  }
  for(int i=0;i<nc;){
   if(cn[i].ready){
    sock_timeout(cn[i].fd,5,30);
    handle(cn[i].fd);
    sc1(57,cn[i].fd);
    cn[i]=cn[nc-1];nc--;
    continue;
   }
   if(++cn[i].age>15){ /* ~3 c без запроса: это предзагрузка браузера */
    sc1(57,cn[i].fd);
    cn[i]=cn[nc-1];nc--;
    continue;
   }
   i++;
  }
 }
 return 0;
}
void _start(void){s64 r=main();sc1(93,r);for(;;){}}
