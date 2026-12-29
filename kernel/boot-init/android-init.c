// SPDX-License-Identifier: GPL-2.0
// T811M production early userspace. No diagnostic gadget or timer.
typedef long word;
#define sc(n,a,b,c,d,e) syscall5(n,(word)(a),(word)(b),(word)(c),(word)(d),(word)(e))
static inline word syscall5(word n,word a,word b,word c,word d,word e) {
 register word x8 asm("x8")=n,x0 asm("x0")=a,x1 asm("x1")=b,x2 asm("x2")=c,x3 asm("x3")=d,x4 asm("x4")=e;
 asm volatile("svc 0":"+r"(x0):"r"(x8),"r"(x1),"r"(x2),"r"(x3),"r"(x4):"memory","cc");
 return x0;
}
static void waitsec(int s){word ts[]={s,0};sc(101,ts,0,0,0,0);}
static void mountfs(char *path,char *fs){
 sc(34,-100,path,0755,0,0);
 sc(40,fs,path,fs,0,0);
}
static int slen(char *p){int n=0;while(p[n])n++;return n;}
static int writefile(char *path,char *s){
 word fd=sc(56,-100,path,1,0,0);
 if(fd<0)return fd;
 int n=sc(64,fd,s,slen(s),0,0);
 sc(57,fd,0,0,0,0);
 return n;
}
static int equal(char *a,char *b){while(*a&&*a==*b){a++;b++;}return *a==*b;}
static int loadko(char *path){
 int fd=sc(56,-100,path,0,0,0);
 if(fd<0)return fd;
 int result=sc(273,fd,"",0,0,0);
 sc(57,fd,0,0,0,0);
 return result;
}
#include "order.h"
void _start(void)
{
 char *args[]={"/init",0}, *env[]={"HOME=/","TERM=linux",0};
 mountfs("/sys","sysfs");
 mountfs("/proc","proc");
 for(int k=0;order[k];k++) {
  int rc=loadko(order[k]);
  if(rc==-517 && equal(order[k],"/six/ufs_mtk_rpmb.ko")){waitsec(2);rc=loadko(order[k]);}
  if(rc<0 && !equal(order[k],"/six/t811m_renderfreq.ko")) goto out;
 }
 /* Optional GKI memory devices. The existing post-fs-data action sets up swap. */
 if (loadko("/six/zsmalloc.ko") == 0) loadko("/six/zram.ko");
 /* Optional DDR interface. Failure leaves r8 memory arbitration active. */
 (void)loadko("/six/t811m_ddr.ko");
 /* Complete the MediaTek late_initcall after regulator, ICC and devfreq. */
 (void)loadko("/six/mtk_dvfsrc_start.ko");
 /* T811M HUSB311 owns MUSB role changes, including cold boot. */
 /* After early probing, let Android ueventd handle firmware requests
  * that need the normal userspace loader, including WMT_SOC.cfg. */
 if (writefile("/proc/sys/kernel/firmware_config/force_sysfs_fallback","1") != 1)
  goto out;
 sc(39,"/proc",2,0,0,0);
 sc(39,"/sys",2,0,0,0);
 sc(221,"/android-init",args,env,0,0);
out:
 for(;;){sc(142,0xfee1dead,0x28121969,0xa1b2c3d4,"bootloader",0);waitsec(4);}
}
