"""Owned native-frame walk-off proxy and actual released physics."""
from pathlib import Path
import subprocess
r=Path(__file__).resolve().parents[1];s=(r/'src/NativeHooks/camera_ref.cpp').read_text()
import configparser
ini=configparser.ConfigParser();ini.read(r/'mod/WallSprint.ini')
assert ini.getint('WallSprint','WALLSPRINT_WS_FACE_WALKOFF')==1
assert 'wsFaceWalkoff{false}' in (r/'include/msm2/drive_command.hpp').read_text()
assert 'L"WALLSPRINT_WS_FACE_WALKOFF",0,' in (r/'src/msm2/telemetry.cpp').read_text()
core=''
for name in ['M15_PHYSICS','M16_FALL','M17_CONTACT']:
 core+=s.split('// '+name+'_BEGIN:',1)[1].split('\n',1)[1].split('// '+name+'_END',1)[0]
test=r"""
int main(){
 assert(!FaceWalkoff::noGroundEscape(0.f) && !FaceWalkoff::noGroundEscape(-0.0001f));
 assert(!FaceWalkoff::noGroundEscape(.3f) && FaceWalkoff::noGroundEscape(-.332f));
 assert(FaceWalkoff::noGroundEscape(-1.f) && FaceWalkoff::noGroundEscape(NAN));
 puts("M21kh PASS: level crossing, downward slope and rising escape");
 { // M21ki: recorded edge contact, ground 0.08 -> 0.74 m with flag 2, hero still.
  FlightRefly r;float p0[3]={-315.2f,104.9f,143.3f},p1[3]={-315.3f,104.9f,143.3f},away[3]={-313.f,104.9f,143.3f};
  assert(!r.step(0.1,true,2,0.9f,p0)); // no flight landing yet
  r.landed(10,p0);
  assert(!r.step(10.1,true,2,0.15f,p1)&&!r.step(10.5,true,2,0.74f,p1)&&!r.step(10.7,true,2,0.74f,p1));
  assert(r.step(10.76,true,2,0.74f,p1)&&r.count==1);
  assert(!r.step(10.8,true,2,0.74f,p1)); // one start per landing
  r.landed(11,p0);assert(!r.step(11.1,true,2,0.7f,p1)&&!r.step(11.2,true,1,0.7f,p1)&&!r.step(11.4,true,2,0.7f,p1)); // flag 1 restarts the 0.25 s
  assert(r.step(11.66,true,2,0.7f,p1)&&r.count==2);
  r.landed(12,p0);assert(!r.step(12.1,true,2,0.8f,p1)&&!r.step(12.4,true,2,0.8f,p1)); // third within 10 s: old handling
  r.landed(30,p0);assert(!r.step(30.1,true,2,0.8f,p1)&&r.step(30.4,true,2,0.8f,p1)); // a new 10 s window
  r.landed(40,p0);assert(!r.step(40.1,true,2,0.8f,away)&&!r.step(40.4,true,2,0.8f,away)); // moved 2.2 m: walking, not stuck
  r.landed(41,p0);assert(!r.step(41.1,true,2,0.8f,away,false,false)&&r.step(41.4,true,2,0.8f,away,false,false)); // M21ki-r10: drift with no input
  r.landed(50,p0);assert(!r.step(50.1,true,2,0.5f,p1)&&!r.step(50.5,true,2,0.5f,p1)&&!r.step(50.5,true,0,0.9f,p1)); // near ground or grounded
  r.landed(60,p0);assert(!r.step(60.1,false,2,0.8f,p1)&&!r.step(60.4,false,2,0.8f,p1)); // not held (flying, swing, hop)
  r.landed(70,p0);assert(!r.step(73.1,true,2,0.8f,p1)&&!r.step(73.4,true,2,0.8f,p1)); // later than 3 s
  r.landed(80,p0);assert(!r.step(80.1,true,2,NAN,p1)&&!r.step(80.4,true,2,NAN,p1));
  r.landed(90,p0);assert(!r.step(90.1,true,1,0.1f,p1,true)&&!r.step(90.3,true,2,0.13f,p1,true)&&r.step(90.36,true,1,0.0f,p1,true)); // M21ki-r1 inside corner
  r.landed(91,p0);assert(!r.step(91.1,true,1,0.1f,p1,false)&&!r.step(91.5,true,1,0.1f,p1,false)); // near ground and no side: a landing
  puts("M21ki PASS: no-support flight contact, limits and ordinary landings");
 }
 FaceWalkoff w;float up[3]={1,0,0},move[3]={0,0.08f,0},zero[3]{};
 for(int i=0;i<10;++i)assert(w.step(true,true,1,move,0.016f,up)==0);
 for(int i=0;i<100;++i)assert(w.step(true,true,1,zero,0.016f,up)==0); // zero-step obstacle cannot release
 float fall[3]={0,0,0};bool released=false;
 for(int i=1;i<=30;++i){float noise=i%3==0 ? 4.f : i%3==1 ? -2.f:-2.f;fall[1]=-(26.f*i*0.016f+noise)*0.016f;
   if(w.step(true,true,1,fall,0.016f,up)==1){released=true;break;}}
 assert(released&&w.detector.delay>=0&&w.detector.delay<=0.2);
 FaceFallWindow flat;for(int i=1;i<=100;++i)assert(!flat.push(10+i*0.016,6*0.016,0.016));
 FaceFallWindow gap;for(int i=1;i<=20;++i)gap.push(20+i*0.016,0,0.016);assert(!gap.push(21,1,0.016));assert(!gap.ready);
 assert(w.active&&std::fabs(w.carry[1]-5)<1e-5f);
 // M21jv: preserve a walk-off just after releasing the stick, but never
 // launch a stationary hero with the speed of an earlier walk.
 for(int idleFrames : {2,415}){
   FaceWalkoff idle;
   for(int i=0;i<24;++i)assert(idle.step(true,true,1,move,0.016f,up)==0);
   for(int i=0;i<idleFrames;++i)assert(idle.step(true,true,0,zero,0.016f,up)==0);
   for(int i=1;i<=30&&!idle.active;++i){
     float down[3]={0,-26.f*i*0.016f*0.016f,0};
     idle.step(true,true,0,down,0.016f,up);
   }
   assert(idle.active && std::fabs(idle.carry[1]-(idleFrames==2 ? 5.f : 0.f))<1e-5f);
 }
 puts("M21jv PASS: recent walk-off, long idle, held obstacle");
 for(int i=0;i<20;++i){fall[1]=-(10.7f+i*0.4f)*0.016f;assert(w.step(false,true,0,fall,0.016f,up)==0&&w.active);}
 float p[3]{},v[3]={0,5,0},dash[3]{};
 for(int i=0;i<90;++i){float q[3];generalGravityStep(v,up,33,0.016f,false);releasedAirStep(q,p,v,dash,0.016f);
  assert(std::hypot(q[0]-p[0],q[1]-p[1],q[2]-p[2])<=30*0.0161f);for(int j=0;j<3;++j)p[j]=q[j];}
 assert(p[0]<-20 && p[1]>5 && p[2]==0); // crosses old plane; no world-down gravity
 dash[0]=-18;float q[3];releasedAirStep(q,p,v,dash,0.016f);assert(std::hypot(q[0]-p[0],q[1]-p[1])<=30*0.0161f);
 for(int i=0;i<20;++i)assert(w.step(false,false,1,zero,0.016f,up)==0&&w.active&&w.quiet==0); // worker/no native evidence cannot land
 assert(w.step(false,true,1,zero,0.016f,up)==0);assert(w.step(false,true,1,zero,0.016f,up)==0);
 assert(w.step(false,true,1,zero,0.016f,up)==2&&!w.active);
 FaceWalkoff steady;for(int i=0;i<20;++i){fall[1]=-5.5f*0.016f;assert(steady.step(true,true,1,fall,0.016f,up)==0);}
 steady.step(true,false,1,fall,0.016f,up);assert(!steady.havePrevious);
 FaceContactProbe probe;float origin[3]{},normal[3]={1,0,0},at[3]{},wanted[3];probe.begin(10,origin,normal,at);
 for(int i=0;i<10;++i){for(int k=0;k<3;++k)wanted[k]=at[k];wanted[0]-=0.03f;wanted[1]+=0.01f;probe.limit(at,wanted,normal);for(int k=0;k<3;++k)at[k]=wanted[k];}
 assert(std::fabs(at[0]+0.1f)<1e-5f&&at[1]>0.09f&&probe.used<=0.10001f);
 assert(probe.contact(0.02f,-0.1f)==1&&probe.contact(0.01f,-0.1f)==0&&probe.contact(0.02f,0.1f)==0);
 assert(!probe.advance(10.19)&&!probe.advance(10.21));probe.observe(10.21);assert(probe.advance(10.21));assert(probe.contact(0.02f,-5)==2);
 float before=probe.before[0];wanted[0]=at[0]-1;probe.limit(at,wanted,normal);assert(wanted[0]<-1&&probe.before[0]==at[0]&&before>=at[0]);
 FaceWalkoff early;early.active=true;for(int i=0;i<12;++i)assert(early.step(false,true,0,zero,0.016f,up,0)==0&&early.active); // M21fj: no quiet landing before 0.2 s
 assert(early.step(false,true,0,zero,0.016f,up,0)==2);
 FaceWalkoff deep;deep.active=true;for(int i=0;i<12;++i)assert(deep.step(false,true,0,zero,0.016f,up,-1)==0&&deep.active);
 assert(deep.step(false,true,0,zero,0.016f,up,0)==2);
 FaceWalkoff fly;fly.active=true;fly.flight=true;for(int i=0;i<150;++i)assert(fly.step(false,true,0,zero,0.016f,up,0)==0&&fly.active); // M21jm: a swing release flies on
 for(int i=0;i<60&&fly.active;++i){fly.step(false,true,0,zero,0.016f,up,0);}
 assert(!fly.active&&!fly.flight); // ... and lands quietly only after 3 s
 // M21jx: the side contact at 19:42:45 after the M21jw downward chain.
 FaceContactProbe wall;
 float tilt[3]={0.986182f,0,-0.165664f},side[3]={0,0,-1},hit[3]={0,-1.14f,-0.285f};
 float next[3]={-0.296f,0,0.05f},speed[3]={-29.58f,0,4.97f};
 wall.begin(1,origin,tilt,origin);
 assert(!wall.sideHit(tilt,side,origin,hit));
 wall.observe(1.21);assert(wall.advance(1.21));
 assert(!wall.sideHit(tilt,tilt,origin,hit));
 float direct[3]={0.3f,0,-0.04f},bad[3]={NAN,0,-0.1f},away[3]={0,0,0.1f};
 assert(!wall.sideHit(tilt,side,origin,direct) && !wall.sideHit(tilt,side,origin,bad));
 assert(!wall.sideHit(tilt,side,origin,away));
 assert(wall.sideHit(tilt,side,origin,hit));
 wall.slide(origin,next,speed);
 assert(next[0]==-0.296f && next[1]==0.f && std::fabs(next[2]+0.10f)<1e-5f);
 assert(speed[0]==-29.58f && speed[2]==0.f && wall.sidePush==0.f);
 next[2]=0.05f;wall.slide(origin,next,speed);assert(next[2]==0.05f);
 assert(wall.sideHit(tilt,side,origin,hit));
 wall.begin(2,origin,tilt,origin);assert(wall.sidePush==0.f);
 puts("M21jx PASS: side contact, tangent travel, ordinary contact and reset");
 { // M21ki-r6: recorded refly contact, push only along the face up.
  FaceContactProbe r;float up[3]={0.932149f,0,-0.362076f},hit[3]={0,0,-1},pos[3]={-313.6f,104.3f,143.1f},beg[3]={0,0,0};
  r.begin(1,beg,up,pos);r.clean=true;
  float want[3];for(int i=0;i<3;++i)want[i]=pos[i]+0.144f*up[i];want[1]-=0.93f;
  assert(!r.sideHit(up,hit,pos,want)); // ordinary fall: needs a sideways push
  r.sideOnly=true;r.observe(1.0);
  assert(r.sideHit(up,hit,pos,want)&&std::fabs(r.sidePush-0.10f)<1e-6f&&r.side[2]==-1.f);
  float wall[3]={0,0,-1};assert(!r.sideHit(up,up,pos,want)&&!r.sideHit(up,wall,pos,pos)); // support normal, no push
  r.observe(1.6);assert(r.sideHit(up,hit,pos,want));
  r.observe(2.1);assert(!r.sideHit(up,hit,pos,want)); // < 0.3 m in 1 s: stuck, old landing
  float moved[3]={pos[0]-0.5f,pos[1],pos[2]},want2[3];for(int i=0;i<3;++i)want2[i]=moved[i]+0.05f*up[i];
  r.observe(2.2);assert(r.sideHit(up,hit,moved,want2)&&std::fabs(r.sidePush-0.05f)<1e-3f); // 0.5 m: a new window
  r.begin(3,beg,up,pos);assert(!r.sideOnly&&r.sideT0<0);
  puts("M21ki-r6 PASS: refly side slide, stuck limit and reset");
  { // M21ki-r7: a missing probe in a refly uses the last side.
   FaceContactProbe m;float mp[3]={-320.4f,107.6f,143.5f};m.begin(1,beg,up,mp);m.clean=true;
   float md[3]={mp[0]+0.0015f,mp[1]-0.0356f,mp[2]-0.0620f};
   assert(!m.sideHitRemembered(up,mp,md));          // no side yet
   m.sideOnly=true;assert(!m.sideHitRemembered(up,mp,md));
   m.observe(1.0);assert(m.sideHit(up,hit,mp,md)&&m.haveLastSide);
   m.observe(1.1);assert(m.sideHitRemembered(up,mp,md)&&m.side[2]==-1.f);
   m.sideOnly=false;assert(!m.sideHitRemembered(up,mp,md)); // ordinary fall: never
  }
 }
 // M21jy: the observed corner, order changes, bad geometry and missing evidence.
 float b[30]={-288.613f,75.119f,143.097f},lc[3]={-287.767f,75.119f,142.948f};
 float held[3]={0.984808f,0,-0.173648f},foot[3]={0.999998f,0,-0.002f};
 auto put=[&](int k,const float* n){for(int j=0;j<3;++j)b[3+3*k+j]=n[j];};
 for(int k=0;k<9;++k)put(k,side);
 assert(cornerSupport(b,lc,held,side)==-1);
 put(8,foot);assert(cornerSupport(b,lc,held,side)==-1);
 put(6,foot);assert(cornerSupport(b,lc,held,side)==6);
 put(0,foot);assert(cornerSupport(b,lc,held,side)==0);
 assert(cornerSupport(b,lc,foot,side)==-1 && cornerSupport(b,lc,side,side)==-1);
 { // M21ki-r1: recorded inside corner, face n0 (0.932,0,-0.362), side (0,0,-1), wall (1,0,0)
  float pb[30]{},n0[3]={0.932149f,0,-0.362076f},sd[3]={-0.003f,0,-1.f},wl[3]={1,0,0},bad[3]={0,0,0};
  auto pp=[&](int k,const float* n){for(int j=0;j<3;++j)pb[3+3*k+j]=n[j];};
  for(int k=0;k<9;++k){pp(k,k<8 ? sd : wl);}
  assert(probeSideMajority(pb,n0)==1); // 8:1
  for(int k=0;k<9;++k){pp(k,k<4 ? sd : wl);}
  assert(probeSideMajority(pb,n0)==0); // 4:5
  for(int k=0;k<9;++k){pp(k,n0);}
  assert(probeSideMajority(pb,n0)==0); // flat landing
  pp(3,bad);assert(probeSideMajority(pb,n0)==-1);
 }
 float farAway[3]={-285,75.119f,142.948f},behind[3]={-289.46f,75.119f,142.948f};
 assert(cornerSupport(b,farAway,held,side)==-1 && cornerSupport(b,behind,held,side)==-1);
 assert(cornerSupport(b,bad,held,side)==-1);
 for(auto n:{bad,zero,tilt,away}){put(1,n);assert(cornerSupport(b,lc,held,side)==-1);}
 put(1,foot);put(2,foot);assert(cornerSupport(b,lc,held,side)==-1);
 puts("M21jy PASS: stable corner candidate, sparse, split, remote and invalid samples");
 puts("PASS: M17 probe0.20s/0.10m budget preserves planar travel, +u contact rollback class and deep quiet-landing refusal");
 puts("PASS: M17 noisy0.1s windows detect within0.2s, steady6m/s/gaps refuse, continued world fall never repins");
 puts("PASS: M16 face fall ignores game displacement, carries pre-fall walking velocity, caps30m/s and contact probe retains original-plane rollback");
}
"""
(r/'build').mkdir(exist_ok=True);p=r/'build/face_walkoff_tests.cpp'
p.write_text('#include <algorithm>\n#include <cmath>\n#include <cassert>\n#include <cstdio>\n'+core+test)
subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-pedantic','-fsanitize=address,undefined',str(p),'-o',str(r/'build/face_walkoff_tests')],check=True)
subprocess.run([str(r/'build/face_walkoff_tests')],check=True)
