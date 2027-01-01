"""Feed real gauge decisions to the real charger worker against a synthetic load line.
Not a model of cell chemistry, a power estimate, or a board thermal test."""
from pathlib import Path
import subprocess,tempfile
p=Path(__file__).resolve().parent
def harness(script):
    text=(p/script).read_text()
    local={'__file__':str(p/script)}
    exec(text[:text.index('with tempfile.TemporaryDirectory')],local)
    return local['code'].split('int main(void)')[0]
g=harness('gauge-test.py').replace('#define true 1','')
code=harness('test.py')+g+r"""
int main(void){
 struct mtk_battery g={1,0,0xffff,40,1};
 int worst=0,runs=0;
 for(int k=95;k<=120;k+=5)for(int base=4070;base<=4210;base+=2){
   start();cool(-1);
   int downs=0;
   for(int j=0;j<150;j++){
      int mv=base+(CC-36)*60*k/1000+j/10+((j*17)%5)-2;
      vals[1]=mv;vals[2]=CC*600; vals[3]=battery.temp/10;
      battery.uv=mv*1000;battery.ceiling=t811m_cell_limit(&g);
      int old=CC;
      tick(1);
      if(CC<old)downs++;
      if(CC>33)assert(CC*60000<=battery.ceiling && IN==38);
      if(mv>=4200)assert(CC<=33);
   }
   if(downs>worst)worst=downs;
   cool(1200000);assert(CC<=20 && IN==8);
   runs++;
 }
 printf("PASS %d synthetic 300s traces, worst downward changes per trace %d\n",runs,worst);
}
"""
with tempfile.TemporaryDirectory() as d:
    exe=Path(d)/'coupled'
    subprocess.run(['cc','-O2','-x','c','-','-o',exe],input=code.encode(),check=True)
    subprocess.run([exe],check=True)
