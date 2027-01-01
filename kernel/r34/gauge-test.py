from pathlib import Path
import tempfile,subprocess
t=(Path(__file__).parent/'candidate/mtk_battery.c').read_text()
a=t.find('static int t811m_cell_limit')
body=t[a:t.index('static int battery_psy_get_property',a)] if a>=0 else 'static int t811m_cell_limit(struct mtk_battery *gm){return 1980000;}'
code=r"""
#include <assert.h>
#include <stdio.h>
struct mtk_battery {int is_probe_done,disableGM30,fixed_bat_tmp,ui_soc,cc_soc_ready;};
enum {GAUGE_PROP_BATTERY_EXIST,GAUGE_PROP_BATTERY_VOLTAGE,GAUGE_PROP_BATTERY_CURRENT};
static int vals[]={1,3990,20300,24};
static int err=-1;
#define smp_load_acquire(x) (*(x))
#define READ_ONCE(x) (x)
#define true 1
#define gauge_get_property(x,y) ((x)==err?-1:(*(y)=vals[x],0))
#define force_get_tbat_internal(g,u,out) gauge_get_property(3,out)
""" +body+r"""
int main(void){
 struct mtk_battery g={1,0,0xffff,12,1};
 assert(t811m_cell_limit(&g)==2820000);
 for(err=0;err<4;err++)assert(t811m_cell_limit(&g)==0);
 err=-1;
 for(int t=-20;t<70;t++){
  vals[3]=t;
  for(int v=3000;v<4600;v+=5){
   vals[1]=v;
   int lim=t811m_cell_limit(&g);
   assert(lim>=0 && lim<=2820000 && lim%60000==0);
   if(t<16||t>=39||v<3300||v>=4300)assert(!lim);
   if(t<18||t>=35||v<3500||v>=4200)assert(lim<=1980000);
  }
 }
 int count=0;
 for(int s=0;s<=100;s++) for(int t=15;t<=39;t++) for(int v=4090;v<=4205;v++){
  g.ui_soc=s; vals[1]=v; vals[3]=t;
  int old=s<1||s>=80||t<16||t>=39?0:
   t<18||t>=35||s>=65||v>=4200?1980000:
   t==18||t>=34||v>=4175?2160000:
   t==19||t>=33||v>=4150||s>=55?2400000:
   t==20||t>=32||v>=4125?2580000:2820000;
  int cap=t811m_cell_limit(&g);
  assert(cap<=old && cap>=0 && cap%60000==0);
  count++;
 }
 printf("PASS %d cases bounded by r33\n",count);
 g.ui_soc=40; vals[3]=23;
 vals[1]=4168;assert(t811m_cell_limit(&g)==2340000);
 vals[1]=4172;assert(t811m_cell_limit(&g)==2280000);
 vals[1]=4174;assert(t811m_cell_limit(&g)==2220000);
 vals[1]=4175;assert(t811m_cell_limit(&g)==2160000);
 vals[3]=23;vals[1]=4000;
 vals[2]=29900;assert(!t811m_cell_limit(&g));
 vals[2]=20500;g.fixed_bat_tmp=25;assert(!t811m_cell_limit(&g));
 g.fixed_bat_tmp=0xffff;g.ui_soc=70;assert(t811m_cell_limit(&g)<=1980000);
 g.ui_soc=20;vals[0]=0;assert(!t811m_cell_limit(&g));
 puts("PASS 28800 temperature/voltage cases and sensor failure, fixed temperature, overcurrent, SOC, removal");
}
"""
with tempfile.TemporaryDirectory() as d:
 exe=Path(d)/'gauge'
 subprocess.run(['cc','-O1','-x','c','-','-o',exe],input=code.encode(),check=True)
 subprocess.run([exe],check=True)
