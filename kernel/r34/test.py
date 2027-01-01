"""Host-side policy integration tests using the actual update and cooling paths."""
from pathlib import Path
import tempfile,subprocess
p=Path(__file__).resolve().parent
src=(p/'candidate/t811m_supply.c').read_text()
bat=(p/'candidate/mtk_battery.c').read_text()
def section(a,b):
 i=src.index(a)
 return src[i:src.index(b,i)]
code=r"""
#include <assert.h>
#include <stdio.h>
#include <stdbool.h>
#include <errno.h>
typedef unsigned char u8;
typedef unsigned long long u64;
typedef int spinlock_t;
struct mutex {int dummy;};
struct delayed_work {int dummy;};
struct notifier_block {int dummy;};
struct i2c_client {int reg[32];};
union power_supply_propval {int intval;};
enum power_supply_property {POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT_MAX};
struct power_supply {int soc,temp,uv,health,present,ceiling;};
struct work_struct {struct monitor *m;};
static struct power_supply battery;
static int offer,fail=-1,wfail=-1;
static u64 simtime;
#define ktime_get_boottime() simtime
#define ktime_divns(t,unit) (t)
#define POWER_SUPPLY_PROP_CAPACITY soc
#define POWER_SUPPLY_PROP_TEMP temp
#define POWER_SUPPLY_PROP_HEALTH health
#define POWER_SUPPLY_PROP_VOLTAGE_NOW uv
#define POWER_SUPPLY_PROP_PRESENT present
#define POWER_SUPPLY_HEALTH_GOOD 1
#define value(p,f) ((p)->f)
#define power_supply_get_by_name(n) (&battery)
#define power_supply_put(x) ((void)0)
#define power_supply_get_drvdata(x) (&mtest)
#define contract() offer
#define i2c_smbus_read_byte_data(c,r) ((r)==fail ? -EIO:(c)->reg[r])
static int wr(struct i2c_client *c,int r,int v){
 assert(r==0 || r==2 || r==4 || r==6);
 if(r==4 && v>c->reg[4])assert(v<=47);
 if(r==6)assert(v<=c->reg[6]);
 if(wfail==r)return -EIO;
 c->reg[r]=v;return 0;
}
#define i2c_smbus_write_byte_data(c,r,v) wr(c,r,v)
#define min(a,b) ((a)<(b)?(a):(b))
#define max(a,b) ((a)>(b)?(a):(b))
#define READ_ONCE(x) (x)
#define WRITE_ONCE(x,v) ((x)=(v))
#define container_of(w,t,f) ((w)->m)
#define to_delayed_work(w) w
#define mutex_lock(x) ((void)0)
#define mutex_unlock(x) ((void)0)
#define dev_err_ratelimited(...) ((void)0)
#define power_supply_changed(...) ((void)0)
#define schedule_delayed_work(...) ((void)0)
"""
code+=section('struct monitor {','static enum power_supply_property')
code+='static struct monitor mtest;\n'
code+=section('static int cap_field','/* Read the contract')
code+=section('static bool normal_battery','static int pause_monitor')
code=code.replace('value(bat, POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT_MAX)','bat->ceiling')
code+=r"""
static struct i2c_client chip;
#define CC (chip.reg[4])
#define IN (chip.reg[0]&63)
static void cool(int v){
 union power_supply_propval arg={.intval=v};
 assert(!set_thermal_limit(NULL,POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT_MAX,&arg));
}
static void start(void){
 chip=(struct i2c_client){.reg={[0]=8,[2]=0x40,[3]=0x10,[4]=33,[6]=128,[7]=8,[11]=0x74,[17]=0xc0}};
 mtest=(struct monitor){.client=&chip,.board_ok=true,.ichg_cap=-1,.ichg_saved=-1,.ichg_ours=-1};
 battery=(struct power_supply){6,240,3950000,1,1,2820000};
 offer=2000;fail=wfail=-1;simtime=100;
}
static void tick(int n){
 struct work_struct w={&mtest};
 for(int i=0;i<n;i++){int old=CC;update(&w);if(CC>33&&CC>old)assert(CC-old<=3 && IN==38);simtime+=2;}
}
static void fast(void){
 start();cool(-1);tick(4);assert(CC==33);tick(60);assert(CC==47 && IN==38);
}
int main(void){
 start();cool(-1);tick(3);assert(IN==8);tick(1);assert(IN==13 && CC==33);
 for(int j=0;j<10;j++){struct work_struct w={&mtest};update(&w);assert(IN==18 && CC==33);}
 for(int j=0;j<4;j++){int old=IN;tick(1);assert(IN<=old+5 && CC==33);}
 tick(8);assert(IN==38);
 start();cool(-1);tick(5);chip.reg[19]=0xe6;tick(1);assert(IN==8 && CC==33);
 chip.reg[19]=0x26;tick(26);assert(IN==8 && CC==33);
 tick(12);assert(IN==38);
 start();cool(-1);tick(5);offer=0;tick(1);assert(IN==8 && CC==33);
 start();cool(-1);tick(5);cool(1400000);assert(CC==23 && IN==8);
 start();cool(-1);tick(5);battery.present=0;tick(1);assert(IN==8 && CC==33);
 start();cool(-1);tick(5);chip.reg[12]=1;tick(1);assert(IN==8 && CC==33);
 start();cool(-1);chip.reg[19]=0xe6;tick(8);assert(IN==8 && CC==33);
 chip.reg[19]=0x26;tick(1);assert(IN==8);tick(1);assert(IN==13);
 fast();chip.reg[0]=8;tick(1);assert(IN==8 && CC==33);tick(1);assert(IN==8 && CC==33);
 start();cool(-1);tick(7);simtime+=7;tick(1);assert(IN==8 && CC==33);
 fast();offer=0;tick(1);assert(CC==33 && IN<=8);
 start();tick(60);assert(CC==33);
 start();mtest.board_ok=false;cool(-1);tick(70);assert(CC==33);
 fast();cool(2600000);assert(CC==33 && IN<=8);tick(10);assert(CC==33);
 cool(1400000);assert(CC==23);cool(-1);tick(1);assert(CC==33);
 fast();cool(0);assert(CC==0 && IN<=8);
 // Approach 4.175V one DAC step at a time. A reduced limit is immediate.
 start();cool(-1);battery.ceiling=2400000;tick(15);assert(CC==36);
 tick(6);assert(CC==37);tick(6);assert(CC==38);tick(6);assert(CC==39);
 battery.ceiling=2340000;tick(20);assert(CC==39);
 battery.ceiling=2400000;tick(1);assert(CC==39);
 tick(6);assert(CC==40);
 battery.ceiling=2160000;tick(1);assert(CC==36);
 battery.ceiling=2340000;tick(11);assert(CC==36);
 tick(1);assert(CC==37);tick(6);assert(CC==38);tick(6);assert(CC==39);
 battery.ceiling=2400000;tick(5);assert(CC==39);
 cool(1200000);assert(CC==20 && IN==8);
 puts("PASS fine ramp, single-sample rejection, bounded recovery and cooler override");
 // r33 replay: 2.4 A -> 2.16 at 4175, then 4149 mV (2.58 ceiling).
 start();cool(-1);battery.ceiling=2400000;tick(45);assert(CC==40);
 battery.ceiling=2160000;tick(1);assert(CC==36);
 battery.ceiling=2580000;tick(12);assert(CC==37);
 battery.ceiling=2400000;tick(6);assert(CC==38);
 battery.ceiling=2340000;tick(6);assert(CC==39);
 battery.ceiling=2400000;tick(5);assert(CC==39);
 tick(1);assert(CC==40);
 battery.ceiling=2160000;tick(1);assert(CC==36);
 battery.ceiling=2280000;tick(24);assert(CC==36);
 offer=0;tick(1);assert(CC==33 && IN==8 && !mtest.rejected);
 puts("PASS r33 4175 -> 4149 mV replay, 60s rejected level and detach reset");
 fast();battery.ceiling=-ENODATA;tick(1);assert(CC==33 && IN<=8);
 fast();battery.ceiling=2160000;tick(1);assert(CC==36);
 battery.ceiling=2820000;tick(28);assert(CC==36);tick(20);assert(CC>36);
 fast();battery.ceiling=1980000;tick(1);battery.ceiling=2820000;tick(25);assert(CC==33);
 fast();battery.uv=4300000;tick(1);assert(CC==33 && IN<=8);
 fast();battery.temp=390;tick(1);assert(CC==33 && IN<=8);
 fast();battery.soc=80;tick(1);assert(CC==33 && IN<=8);
 fast();battery.present=0;tick(1);assert(CC==33 && IN<=8);
 fast();offer=1500;tick(1);assert(CC==33 && IN<=28);
 fast();CC=20;tick(60);assert(CC==20);
 fast();chip.reg[11]=0;tick(1);assert(CC==33 && IN<=8);
 fast();chip.reg[3]=0;tick(1);assert(CC==33 && IN<=8);
 fast();chip.reg[7]=0;tick(1);assert(CC==33 && IN<=8);
 fast();chip.reg[12]=1;tick(10);assert(CC==33 && IN<=8);
 fast();chip.reg[12]=1;tick(1);chip.reg[12]=0;tick(8);assert(CC==33 && IN<=8);
 fast();battery.ceiling=0;tick(1);battery.ceiling=2820000;tick(4);assert(CC==33 && IN<=8);
 fast();chip.reg[4]=25;cool(2600000);tick(5);assert(CC==25 && IN<=8);
 fast();mtest.paused=1;tick(1);assert(CC==33);
 fast();chip.reg[6]=132;tick(1);assert(chip.reg[6]==128);
 fast();simtime+=60;tick(1);assert(CC==33);
 fast();battery.soc=1;battery.temp=150;tick(1);assert(CC==33 && IN<=8);
 fast();offer=1000;tick(4);assert(CC==33 && IN<=18);
 fast();chip.reg[14]=128;tick(1);assert(CC==33 && IN<=8);
 fast();chip.reg[19]=128;tick(1);assert(CC==33 && IN<=8);
 // Replay the observed 0x66 after changing IIN. No upward ICHG while limited.
 start();cool(-1);chip.reg[19]=0x66;tick(10);assert(CC==33 && IN==38 && mtest.gate==4);
 chip.reg[19]=0x26;tick(5);assert(CC==33);tick(45);assert(CC==47);
 chip.reg[19]=0x66;tick(1);assert(CC==33 && IN==38);
 tick(40);assert(CC==33 && IN==38);chip.reg[19]=0x26;tick(6);assert(CC==33);
 chip.reg[19]=0x66;chip.reg[12]=1;tick(1);assert(CC==33 && IN<=8);
 fast();chip.reg[19]=0xc0;tick(1);assert(CC==33 && IN<=8);

 fast();chip.reg[17]=0xbb;tick(1);assert(CC==33);
 fast();simtime+=30;tick(1);assert(CC==33);
 for(int i=0;i<32;i++){
  if(!(i==0||i==2||i==3||i==4||i==6||i==7||i==11||i==12||i==14||i==17||i==19))continue;
  fast();fail=i;tick(1);assert(CC<=33||IN<=8);fail=-1;tick(1);assert(CC<=33);
 }
 fast();wfail=4;offer=0;tick(1);assert(IN<=8);wfail=-1;tick(1);assert(CC==33);
 puts("PASS ramp, thermal priority, invalid samples, detach, stale work, 11 I2C read faults and write failure");
}
"""
with tempfile.TemporaryDirectory() as d:
 exe=Path(d)/'policy'
 subprocess.run(['cc','-O1','-Wall','-Werror','-x','c','-','-o',exe],input=code.encode(),check=True)
 subprocess.run([exe],check=True)
