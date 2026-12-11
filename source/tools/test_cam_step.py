"""M21hv: the step-aware camera up (include/msm2/cam_step.hpp)."""
from pathlib import Path
import subprocess
root=Path(__file__).resolve().parents[1]
unit=root/'build/cam_step_tests.cpp'; unit.parent.mkdir(exist_ok=True)
unit.write_text('#include <cassert>\n#include <cstdio>\n#include "msm2/cam_step.hpp"\n'+r'''
using C=ws::CamStep;
// surface up in the x/y plane at angle a (deg, 0 = world up) that moves to the key angles at 360 deg/s
struct Run { float peak{}, total{}, end{}; int leans{}, returns{}, commits{}; };
Run run(const float (*keys)[2], int n, float strength, float seconds) {
  C c; float world[3]{0,1,0}; c.reset(world); Run r; float a=0, cam[3]{0,1,0};
  for (double t=0; t<seconds; t+=1./60) { float goal=0; for(int i=0;i<n;++i) if(t>=keys[i][0]) goal=keys[i][1];
    a += std::fmax(-6.f, std::fmin(6.f, goal-a)); float up[3]{std::sin(a/57.29578f),std::cos(a/57.29578f),0};
    auto e=c.update(up,t,1.f/60,true,strength,0.6f); r.leans+=e==C::Lean; r.returns+=e==C::Return; r.commits+=e==C::Commit;
    assert(std::fabs(std::hypot(up[0],up[1],up[2])-1)<1e-3f);
    float next[3]; float d=C::deg(cam,up); C::toward(cam,up,std::fmin(d,4.f),next); r.total+=C::deg(cam,next); C::copy(cam,next);
    r.peak=std::fmax(r.peak,std::atan2(cam[0],cam[1])*57.29578f); }
  r.end=std::atan2(cam[0],cam[1])*57.29578f; return r; }
int main(){ std::setvbuf(stdout,nullptr,_IONBF,0);
  const float step[][2]={{0.2f,90},{0.8f,0}}, wall[][2]={{0.2f,90}}, two[][2]={{0.2f,45},{0.7f,90}}, over[][2]={{0.2f,90},{0.7f,180}}, slope[][2]={{0.2f,20}};
  Run r=run(step,2,1,4); printf("step: peak %.0f total %.0f end %.1f\n",r.peak,r.total,r.end); assert(r.peak<55&&r.total<110&&std::fabs(r.end)<1&&r.leans==1&&r.returns==1&&r.commits==0);
  r=run(step,2,0,4); printf("step, off: peak %.0f total %.0f\n",r.peak,r.total); assert(r.peak>85&&r.total>170);
  r=run(wall,1,1,4); printf("wall: peak %.0f total %.0f end %.1f\n",r.peak,r.total,r.end); assert(std::fabs(r.end-90)<1&&r.total<92&&r.commits==1);
  r=run(two,2,1,4); printf("two 45 deg turns: total %.0f end %.1f\n",r.total,r.end); assert(std::fabs(r.end-90)<1&&r.total<92);
  r=run(over,2,1,4); printf("over a thin wall: total %.0f end %.1f\n",r.total,r.end); assert(std::fabs(std::fabs(r.end)-180)<2&&r.total<184);
  r=run(slope,1,1,2); printf("slope: end %.1f leans %d\n",r.end,r.leans); assert(std::fabs(r.end-20)<1&&r.leans==0);
  puts("PASS: M21hv step-aware camera up"); }
''')
subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-pedantic','-fsanitize=address,undefined','-I'+str(root/'include'),str(unit),'-o',str(root/'build/cam_step_tests')],check=True)
subprocess.run([str(root/'build/cam_step_tests')],check=True)
code=(root/'src/NativeHooks/camera_ref.cpp').read_text(encoding='utf-8-sig')
assert 'camStep.update(tgt' in code and 'CAMERA_STEP_SMOOTH' in (root/'mod/WallSprint.ini').read_text(encoding='utf-8-sig')
print('M21hv PASS')
