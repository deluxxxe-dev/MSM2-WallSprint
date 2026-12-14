#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#include <cstdint>
#include <cstdio>
#include <cstdarg>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>
#include <exception>
#include "msm2/drive_command.hpp"
#include "msm2/ws_settings.hpp"
#include "msm2/sdk_bridge.hpp"
#include "msm2/orientation_log.hpp"
#include "msm2/wallrun_hooks.hpp"
#include "msm2/request_presence.hpp"
#include "version.hpp"
#include "GameInterop/log_file.hpp"
#include "msm2/actor_writer.hpp"
#include "msm2/orientation_trace.hpp"
#include "msm2/orientation_source.hpp"
#include "NativeHooks/native_source_override.hpp"
#include "NativeHooks/immediate_reset_trace.hpp"
#include "NativeHooks/reset_copy_source.hpp"
#include "NativeHooks/camera_ref.hpp"
#include "msm2/actor_writer.hpp"
#include <cstdlib>
#include <limits>
#include <algorithm>
namespace {
HMODULE instance{};
SRWLOCK lifecycle=SRWLOCK_INIT,logLock=SRWLOCK_INIT;
HANDLE stopEvent{},workerHandle{},logFile=INVALID_HANDLE_VALUE;
DWORD workerId{};
std::wstring executablePath(){std::vector<wchar_t> path(32768);DWORD n=GetModuleFileNameW(nullptr,path.data(),static_cast<DWORD>(path.size()));if(!n||n>=path.size())return {};return {path.data(),n};}
std::wstring directory(const std::wstring& path){auto pos=path.find_last_of(L"\\/");return pos==std::wstring::npos?L".":path.substr(0,pos);}
ws::logging::Session logSession;
void openLog(){logFile=logSession.open(executablePath());}
void closeLog(){AcquireSRWLockExclusive(&logLock);if(logFile!=INVALID_HANDLE_VALUE){CloseHandle(logFile);logFile=INVALID_HANDLE_VALUE;}ReleaseSRWLockExclusive(&logLock);}
bool buildIdentity(){
 bool versionMatches=false,hashMatches=false;
 auto path=executablePath();auto name=path.substr(path.find_last_of(L"\\/")+1);
 msm2::writeLog("process=%ls expected=Spider-Man2.exe (no identity restriction based only on filename)",name.c_str());
 DWORD unused=0;auto size=GetFileVersionInfoSizeW(path.c_str(),&unused);
 bool gotVersion=false;
 if(size){std::vector<std::uint8_t> data(size);if(GetFileVersionInfoW(path.c_str(),0,size,data.data())){VS_FIXEDFILEINFO* info=nullptr;UINT len=0;if(VerQueryValueW(data.data(),L"\\",reinterpret_cast<void**>(&info),&len)&&len>=sizeof(*info)&&info->dwSignature==0xfeef04bd){msm2::writeLog("exe_version=%u.%u.%u.%u",HIWORD(info->dwFileVersionMS),LOWORD(info->dwFileVersionMS),HIWORD(info->dwFileVersionLS),LOWORD(info->dwFileVersionLS));gotVersion=true;versionMatches=info->dwFileVersionMS==MAKELONG(810,2)&&info->dwFileVersionLS==0;}}}
 if(!gotVersion)msm2::writeLog("exe_version=unavailable Win32Error=%lu",GetLastError());
 auto base=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 nt{};
 if(msm2::readMemory(base,&dos,sizeof(dos))&&dos.e_magic==IMAGE_DOS_SIGNATURE&&dos.e_lfanew>0&&dos.e_lfanew<1024*1024&&msm2::readMemory(base+dos.e_lfanew,&nt,sizeof(nt))&&nt.Signature==IMAGE_NT_SIGNATURE)msm2::writeLog("PE timestamp=0x%08lx SizeOfImage=0x%08lx machine=0x%04x",nt.FileHeader.TimeDateStamp,nt.OptionalHeader.SizeOfImage,nt.FileHeader.Machine);
 BCRYPT_ALG_HANDLE algorithm=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;DWORD objectSize=0,returned=0;std::vector<UCHAR> object;
 bool ok=BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0;
 if(ok)ok=BCryptGetProperty(algorithm,BCRYPT_OBJECT_LENGTH,reinterpret_cast<PUCHAR>(&objectSize),sizeof(objectSize),&returned,0)>=0;
 if(ok){object.resize(objectSize);ok=BCryptCreateHash(algorithm,&hash,object.data(),objectSize,nullptr,0,0)>=0;}
 HANDLE file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
 if(file==INVALID_HANDLE_VALUE)ok=false;
 std::vector<UCHAR> buffer(1024*1024);DWORD read=0;
 while(ok){if(WaitForSingleObject(stopEvent,0)==WAIT_OBJECT_0){ok=false;break;}if(!ReadFile(file,buffer.data(),static_cast<DWORD>(buffer.size()),&read,nullptr)){ok=false;break;}if(!read)break;ok=BCryptHashData(hash,buffer.data(),read,0)>=0;}
 UCHAR digest[32]{};if(ok)ok=BCryptFinishHash(hash,digest,sizeof(digest),0)>=0;
 if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);
 if(hash)BCryptDestroyHash(hash);
 if(algorithm)BCryptCloseAlgorithmProvider(algorithm,0);
 if(ok){char text[65]{};for(unsigned i=0;i<32;++i)snprintf(text+i*2,3,"%02x",digest[i]);msm2::writeLog("exe_file_sha256=%s (on-disk executable, not relocated memory)",text);hashMatches=std::strcmp(text,"c9b912eff96facb746a705ac8b0b83c29faa7bbe53d984a0c5eb45efd0b738c9")==0;}else msm2::writeLog("exe_file_sha256=unavailable");
 msm2::writeLog("SDK version=SM2ScriptTemplate source commit %s; no external SDK DLL",msm2::templateCommit);
 bool accepted=_wcsicmp(name.c_str(),L"Spider-Man2.exe")==0&&versionMatches&&hashMatches;
 msm2::writeLog("target_build_gate=%s required=Spider-Man2.exe_2.810.0.0_and_previous_user_log_SHA256",accepted?"ACCEPTED":"REJECTED");
 return accepted;
}
bool foreground(){DWORD pid=0;GetWindowThreadProcessId(GetForegroundWindow(),&pid);return pid==GetCurrentProcessId();}
bool pressed(int key,bool& wasDown){bool down=foreground()&&(GetAsyncKeyState(key)&0x8000);bool edge=down&&!wasDown;wasDown=down;return edge;}
struct Settings {bool orientation{},audit=true,surface{};unsigned interval=100;msm2::hooks::Options hooks;msm2::request_presence::Config presence;ws::planar::Config planar;msm2::trace::Config trace;msm2::input::Config input;msm2::native_source::Config source;};
// M21hw (owner 2026-11-06 / 2026-12-11): the player settings of WallSprint.ini, read at the start and again after the file changed.
// PRESET=name in [WallSprintSettings] puts the keys of [Preset.name] over [WallSprintSettings]; players can add their own sections.
void loadPlayerSettings(const std::wstring& path,const char* why){
 wchar_t preset[64]{};GetPrivateProfileStringW(L"WallSprintSettings",L"PRESET",L"",preset,64,path.c_str());
 const std::wstring section=std::wstring(L"Preset.")+preset;
 auto f=[&](const wchar_t* key,float def,float low,float high){
  wchar_t t[64]{};if(preset[0])GetPrivateProfileStringW(section.c_str(),key,L"",t,64,path.c_str());
  if(!t[0])GetPrivateProfileStringW(L"WallSprintSettings",key,L"",t,64,path.c_str());
  wchar_t* e=nullptr;float v=std::wcstof(t,&e);return std::clamp((t[0]&&e&&*e==0&&std::isfinite(v))?v:def,low,high);};
 ws::settings::turnRateDegPerSec.store(f(L"TURN_RATE_DEG_PER_SEC",400.f,30.f,2000.f));
 ws::settings::mouseManualMs.store(unsigned(f(L"MOUSE_MANUAL_MS",150.f,0.f,2000.f)));
 ws::settings::stickManualThreshold.store(f(L"STICK_MANUAL_THRESHOLD",0.2f,0.05f,0.9f));
 ws::settings::cameraTurnDegPerSec.store(f(L"CAMERA_TURN_DEG_PER_SEC",240.f,60.f,720.f));
 ws::settings::cameraStepSmooth.store(f(L"CAMERA_STEP_SMOOTH",1.f,0.f,1.f));
 ws::settings::cameraStepHoldSec.store(f(L"CAMERA_STEP_HOLD_MS",600.f,100.f,3000.f)/1000.f);
 ws::settings::faceZipSpeed.store(f(L"FACE_ZIP_SPEED",18.f,5.f,40.f));
 ws::settings::faceParkour.store(f(L"FACE_PARKOUR",1.f,0.f,1.f)>=0.5f);ws::settings::faceSwing.store(f(L"FACE_SWING",1.f,0.f,1.f)>=0.5f);ws::settings::faceWings.store(f(L"FACE_WINGS",1.f,0.f,1.f)>=0.5f);ws::settings::autoWrap.store(f(L"AUTO_WRAP",1.f,0.f,1.f)>=0.5f);ws::settings::faceSwingSpeed.store(f(L"FACE_SWING_SPEED",1.4f,1.f,2.f));
 ws::settings::cameraClear.store(f(L"CAMERA_CLEAR_VIEW",1.f,0.f,1.f)>=0.5f);
 ws::settings::cameraKeepFollow.store(f(L"CAMERA_KEEP_FOLLOW",1.f,0.f,1.f)>=0.5f);
 ws::settings::surfaceRays.store(f(L"SURFACE_RAYS",1.f,0.f,1.f)>=0.5f);
 const float centre=f(L"CAMERA_AUTOCENTER",GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_CAMERA_AUTOCENTER",0,path.c_str())==1?1.f:0.f,0.f,1.f);
 ws::drive::cameraAutoCenter.store(centre>=0.5f);
 {wchar_t t[64]{};auto text=[&](const wchar_t* key,const wchar_t* def){t[0]=0;if(preset[0])GetPrivateProfileStringW(section.c_str(),key,L"",t,64,path.c_str());if(!t[0])GetPrivateProfileStringW(L"WallSprintSettings",key,def,t,64,path.c_str());};
  static const struct{const wchar_t* name;unsigned bit;} pads[]={{L"NONE",0},{L"MENU",1},{L"VIEW",2},{L"DPAD_UP",0x40},{L"DPAD_DOWN",0x80},{L"DPAD_LEFT",0x100},{L"DPAD_RIGHT",0x200},{L"L3",0x1000},{L"R3",0x2000}};
  text(L"WS_SWITCH_PAD_BUTTON",L"DPAD_UP");for(const auto& b:pads)if(!_wcsicmp(t,b.name))ws::settings::switchPadMask.store(b.bit);
  text(L"WS_SWITCH_KEY",L"F7");int vk=-1;if(!_wcsicmp(t,L"NONE"))vk=0;else if((t[0]==L'F'||t[0]==L'f')&&t[1]){const long n=std::wcstol(t+1,nullptr,10);if(n>=1&&n<=24)vk=VK_F1+int(n)-1;}else if(t[0]&&!t[1]){const wchar_t c=t[0]>=L'a'&&t[0]<=L'z'?wchar_t(t[0]-32):t[0];if((c>=L'A'&&c<=L'Z')||(c>=L'0'&&c<=L'9'))vk=int(c);}
  if(vk>=0)ws::settings::switchKey.store(vk);}
 ws::settings::switchPresses.store(unsigned(f(L"WS_SWITCH_PRESSES",3.f,2.f,6.f)));ws::settings::switchWindowMs.store(unsigned(f(L"WS_SWITCH_WINDOW_MS",1000.f,300.f,3000.f)));ws::settings::switchSound.store(f(L"WS_SWITCH_SOUND",1.f,0.f,1.f)>=0.5f);
 msm2::writeLog("WS_SWITCH event=config pad_mask=0x%x key=0x%x presses=%u window_ms=%u sound=%u",ws::settings::switchPadMask.load(),unsigned(ws::settings::switchKey.load()),ws::settings::switchPresses.load(),ws::settings::switchWindowMs.load(),unsigned(ws::settings::switchSound.load()));
 msm2::writeLog("WS_SETTINGS event=%s preset=%ls turn_rate_deg_s=%.0f mouse_manual_ms=%u stick_manual_threshold=%.2f camera_turn_deg_s=%.0f camera_step_smooth=%.2f camera_step_hold_s=%.2f face_zip_speed=%.1f camera_autocenter=%u",why,preset[0]?preset:L"none",
  ws::settings::turnRateDegPerSec.load(),ws::settings::mouseManualMs.load(),ws::settings::stickManualThreshold.load(),ws::settings::cameraTurnDegPerSec.load(),ws::settings::cameraStepSmooth.load(),ws::settings::cameraStepHoldSec.load(),ws::settings::faceZipSpeed.load(),unsigned(ws::drive::cameraAutoCenter.load()));
}
std::wstring settingsPath(){wchar_t modulePath[32768]{};DWORD length=GetModuleFileNameW(instance,modulePath,32768);return directory(length?std::wstring(modulePath,length):executablePath())+L"\\WallSprint.ini";}
// Worker thread, once per second: a newer write time of the file reads the player settings again.
void watchPlayerSettings(){
 static ULONGLONG next=0;static FILETIME seen{};const ULONGLONG now=GetTickCount64();if(now<next)return;next=now+1000;
 static const std::wstring path=settingsPath();WIN32_FILE_ATTRIBUTE_DATA data{};if(!GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&data))return;
 const bool first=!seen.dwLowDateTime&&!seen.dwHighDateTime,changed=CompareFileTime(&seen,&data.ftLastWriteTime)!=0;seen=data.ftLastWriteTime;
 if(changed&&!first)loadPlayerSettings(path,"file_changed");
}
Settings settings(){
 wchar_t modulePath[32768]{};DWORD length=GetModuleFileNameW(instance,modulePath,32768);
 std::wstring path=directory(length?std::wstring(modulePath,length):executablePath())+L"\\WallSprint.ini";
 Settings result;result.hooks.surfaceTelemetry=false;
 auto number=[&](const wchar_t* key,const wchar_t* fallback){wchar_t text[64]{};GetPrivateProfileStringW(L"WallSprint",key,fallback,text,64,path.c_str());wchar_t* end=nullptr;float value=std::wcstof(text,&end);return end&&end!=text&&!*end?value:std::numeric_limits<float>::quiet_NaN();};
 result.source.debug=GetPrivateProfileIntW(L"WallSprint",L"DEBUG_LOG",1,path.c_str())==1;
 result.source.enabled=GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_ENABLE",0,path.c_str())==1;
 result.source.sourceOverride=GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_NATIVE_SOURCE_OVERRIDE",0,path.c_str())==1;
 msm2::writeLog("WALL_MOTION_CONFIG ini_path=%ls requested_override=%u selection=restart_required",path.c_str(),unsigned(result.source.sourceOverride));
 loadPlayerSettings(path,"start");
 ws::drive::jumpConfigWrite.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_JUMP_CONFIG_WRITE",0,path.c_str())==1);
 msm2::writeLog("WS_JUMP_CONFIG_WRITE enabled=%u key=WALLSPRINT_JUMP_CONFIG_WRITE default=0",unsigned(ws::drive::jumpConfigWrite.load()));
 ws::drive::jumpHoldbackTest.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_JUMP_HOLDBACK_TEST",0,path.c_str())==1);
 msm2::writeLog("WS_JUMP_HOLDBACK_TEST enabled=%u key=WALLSPRINT_JUMP_HOLDBACK_TEST default=0",unsigned(ws::drive::jumpHoldbackTest.load()));
 ws::drive::wsChargeJump.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_WS_CHARGE_JUMP",0,path.c_str())==1);
 msm2::writeLog("WS_CHARGE_JUMP enabled=%u key=WALLSPRINT_WS_CHARGE_JUMP default=0",unsigned(ws::drive::wsChargeJump.load()));
 ws::drive::wsVelocityWrite.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_WS_VELOCITY_WRITE",0,path.c_str())==1);
 msm2::writeLog("WS_VELOCITY_WRITE enabled=%u key=WALLSPRINT_WS_VELOCITY_WRITE default=0",unsigned(ws::drive::wsVelocityWrite.load()));
 ws::drive::velocityProbe.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_VELOCITY_PROBE",0,path.c_str())==1);
 msm2::writeLog("WS_VELOCITY_PROBE enabled=%u key=WALLSPRINT_VELOCITY_PROBE default=0",unsigned(ws::drive::velocityProbe.load()));
 ws::drive::wsGravityTest.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_WS_GRAVITY_TEST",0,path.c_str())==1);
 msm2::writeLog("WS_GRAVITY_TEST enabled=%u key=WALLSPRINT_WS_GRAVITY_TEST default=0",unsigned(ws::drive::wsGravityTest.load()));
 ws::drive::wsGravityDuringWs.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_WS_GRAVITY_DURING_WS",0,path.c_str())==1);
 msm2::writeLog("WS_GRAVITY_DURING_WS enabled=%u key=WALLSPRINT_WS_GRAVITY_DURING_WS default=0",unsigned(ws::drive::wsGravityDuringWs.load()));
 ws::drive::wsGravityForce.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_WS_GRAVITY_FORCE",0,path.c_str())==1);
 msm2::writeLog("WS_GRAVITY_FORCE enabled=%u key=WALLSPRINT_WS_GRAVITY_FORCE default=0",unsigned(ws::drive::wsGravityForce.load()));
 ws::drive::wsFaceWalkoff.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_WS_FACE_WALKOFF",0,path.c_str())==1);
 msm2::writeLog("WS_FACE_WALKOFF enabled=%u key=WALLSPRINT_WS_FACE_WALKOFF default=0",unsigned(ws::drive::wsFaceWalkoff.load()));
 ws::drive::wsWrRequestDiag.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_WS_WR_REQUEST_DIAG",0,path.c_str())==1);
 msm2::writeLog("WS_WR_REQUEST_DIAG enabled=%u key=WALLSPRINT_WS_WR_REQUEST_DIAG default=0",unsigned(ws::drive::wsWrRequestDiag.load()));
 ws::drive::wsFaceNoWr.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_WS_FACE_NO_WR",0,path.c_str())==1);
 msm2::writeLog("WS_FACE_NO_WR enabled=%u key=WALLSPRINT_WS_FACE_NO_WR default=0",unsigned(ws::drive::wsFaceNoWr.load()));
 ws::drive::wsGroundEntry.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_WS_GROUND_ENTRY",0,path.c_str())==1);
 msm2::writeLog("WS_GROUND_ENTRY enabled=%u key=WALLSPRINT_WS_GROUND_ENTRY default=0",unsigned(ws::drive::wsGroundEntry.load()));
 ws::drive::wsEdgeWrap.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_WS_EDGE_WRAP",0,path.c_str())==1);
 ws::drive::wsWrExitAssist.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_WS_WR_EXIT_ASSIST",0,path.c_str())==1);
 ws::drive::wsFaceRelevel.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_WS_FACE_RELEVEL",0,path.c_str())==1);
 ws::drive::wsCrawlWr.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_WS_CRAWL_WR",0,path.c_str())==1);
 ws::drive::wsCrawlStand.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_WS_CRAWL_STAND",0,path.c_str())==1);
 ws::drive::wsEntryNoJump.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_WS_ENTRY_NO_JUMP",0,path.c_str())==1);
 ws::drive::wsFaceJumpHold.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_WS_FACE_JUMP_HOLD",0,path.c_str())==1);
 ws::drive::wsFaceLandAssist.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_WS_FACE_LAND_ASSIST",0,path.c_str())==1);
 ws::drive::wsWrapGround.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_WS_WRAP_GROUND",0,path.c_str())==1);
 msm2::writeLog("WS_WRAP_GROUND_CONFIG enabled=%u key=WALLSPRINT_WS_WRAP_GROUND default=0",unsigned(ws::drive::wsWrapGround.load()));
 ws::drive::wsWrapPivot.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_WS_WRAP_PIVOT",0,path.c_str())==1);
 msm2::writeLog("WS_WRAP_PIVOT_CONFIG enabled=%u key=WALLSPRINT_WS_WRAP_PIVOT default=0",unsigned(ws::drive::wsWrapPivot.load()));
 ws::drive::wsDodgeCancel.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_WS_DODGE_CANCEL",0,path.c_str())==1);
 msm2::writeLog("WS_DODGE_CANCEL_CONFIG enabled=%u key=WALLSPRINT_WS_DODGE_CANCEL default=0",unsigned(ws::drive::wsDodgeCancel.load()));
 ws::drive::wsKeyboardStick.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_WS_KEYBOARD_STICK",0,path.c_str())==1);
 msm2::writeLog("WS_KEYBOARD_STICK_CONFIG enabled=%u key=WALLSPRINT_WS_KEYBOARD_STICK default=0",unsigned(ws::drive::wsKeyboardStick.load()));
 msm2::writeLog("WS_FACE_LAND_ASSIST_CONFIG enabled=%u key=WALLSPRINT_WS_FACE_LAND_ASSIST default=0",unsigned(ws::drive::wsFaceLandAssist.load()));
 msm2::writeLog("WS_FACE_JUMP_HOLD_CONFIG enabled=%u key=WALLSPRINT_WS_FACE_JUMP_HOLD default=0",unsigned(ws::drive::wsFaceJumpHold.load()));
 msm2::writeLog("WS_BASELINE_FIXES crawl_wr=%u crawl_stand=%u entry_no_jump=%u keys=WALLSPRINT_WS_CRAWL_WR,WALLSPRINT_WS_CRAWL_STAND,WALLSPRINT_WS_ENTRY_NO_JUMP default=0",
   unsigned(ws::drive::wsCrawlWr.load()),unsigned(ws::drive::wsCrawlStand.load()),unsigned(ws::drive::wsEntryNoJump.load()));
 msm2::writeLog("WS_EXPERIMENTS edge_wrap=%u wr_exit_assist=%u face_relevel=%u keys=WALLSPRINT_WS_EDGE_WRAP,WALLSPRINT_WS_WR_EXIT_ASSIST,WALLSPRINT_WS_FACE_RELEVEL default=0",
   unsigned(ws::drive::wsEdgeWrap.load()),unsigned(ws::drive::wsWrExitAssist.load()),unsigned(ws::drive::wsFaceRelevel.load()));
 ws::drive::wsFaceAirFacing.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_WS_FACE_AIR_FACING",0,path.c_str())==1);
 msm2::writeLog("WS_FACE_AIR_FACING enabled=%u key=WALLSPRINT_WS_FACE_AIR_FACING default=0",unsigned(ws::drive::wsFaceAirFacing.load()));
 ws::drive::wsFaceCameraMap.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_WS_FACE_CAMERA_MAP",0,path.c_str())==1);
 msm2::writeLog("WS_FACE_CAMERA_MAP enabled=%u key=WALLSPRINT_WS_FACE_CAMERA_MAP default=0",unsigned(ws::drive::wsFaceCameraMap.load()));
 ws::drive::wsGravityMover.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_WS_GRAVITY_MOVER",0,path.c_str())==1);
 msm2::writeLog("WS_GRAVITY_MOVER enabled=%u key=WALLSPRINT_WS_GRAVITY_MOVER default=0",unsigned(ws::drive::wsGravityMover.load()));
 ws::drive::wsGravitySetPos.store(GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_WS_GRAVITY_SETPOS",0,path.c_str())==1);
 msm2::writeLog("WS_GRAVITY_SETPOS enabled=%u key=WALLSPRINT_WS_GRAVITY_SETPOS default=0",unsigned(ws::drive::wsGravitySetPos.load()));
 result.source.delay=number(L"WALLSPRINT_ENTRY_DELAY",L"0.70");result.source.rotateTime=number(L"WALLSPRINT_ROTATE_TIME",L"0.25");
 result.input.observe=GetPrivateProfileIntW(L"Diagnostics",L"SOURCE_ARGUMENT_CAPTURE",0,path.c_str())==1;
 result.input.enabled=GetPrivateProfileIntW(L"Diagnostics",L"ORIENTATION_SOURCE_DISCOVERY",1,path.c_str())==1;
 result.input.otherArguments=GetPrivateProfileIntW(L"Diagnostics",L"SOURCE_OTHER_ARGUMENT_SNAPSHOTS",0,path.c_str())==1;
 result.input.windowMs=GetPrivateProfileIntW(L"Diagnostics",L"SOURCE_WINDOW_MS",2000,path.c_str());
 result.trace.enabled=GetPrivateProfileIntW(L"Diagnostics",L"ORIENTATION_WRITER_TRACE",0,path.c_str())==1;
 result.trace.windowMs=GetPrivateProfileIntW(L"Diagnostics",L"WRITER_TRACE_WINDOW_MS",350,path.c_str());
 result.planar.enable=GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_ENABLE",1,path.c_str())==1;
 result.planar.orientation=GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_ORIENTATION_WRITE",1,path.c_str())==1;
 result.planar.adhesion=GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_ADHESION_WRITE",0,path.c_str())==1;
 result.planar.movement=GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_MOVEMENT_WRITE",0,path.c_str())==1;
 wchar_t timing[64]{};GetPrivateProfileStringW(L"WallSprint",L"WALLSPRINT_WRITE_TIMING",L"POST_WALLRUN_UPDATE",timing,64,path.c_str());
 result.planar.postUpdate=std::wcscmp(timing,L"POST_WALLRUN_UPDATE")==0;
 result.planar.postDiagnostic=GetPrivateProfileIntW(L"WallSprint",L"WALLSPRINT_POST_UPDATE_DIAGNOSTIC",1,path.c_str())==1;
 result.planar.debug=GetPrivateProfileIntW(L"WallSprint",L"DEBUG_LOG",1,path.c_str())==1;
 result.planar.delay=number(L"WALLSPRINT_ENTRY_DELAY",L"0.70");result.planar.rotateTime=number(L"WALLSPRINT_ROTATE_TIME",L"0.25");result.planar.standoff=number(L"WALLSPRINT_TARGET_STANDOFF",L"0.50");result.planar.maxAdhesion=number(L"WALLSPRINT_MAX_ADHESION_CORRECTION",L"0.05");result.planar.speedScale=number(L"WALLSPRINT_SPEED_SCALE",L"0.70");
 result.orientation=GetPrivateProfileIntW(L"Diagnostics",L"ORIENTATION_DIAGNOSTIC",0,path.c_str())==1;
 result.audit=GetPrivateProfileIntW(L"Diagnostics",L"REFERENCE_AOB_AUDIT",1,path.c_str())==1;
 result.hooks.enabled=GetPrivateProfileIntW(L"Diagnostics",L"WALLRUN_HOOK_DIAGNOSTIC",1,path.c_str())==1;
 const wchar_t* names[]={L"HOOK_WALLRUN_INIT",L"HOOK_WALLRUN_ENTRY",L"HOOK_WALLRUN_UPDATE",L"HOOK_WALLRUN_DEINIT"};
 for(unsigned i=0;i<4;++i)result.hooks.individual[i]=GetPrivateProfileIntW(L"Diagnostics",names[i],1,path.c_str())==1;
 result.hooks.objectDiagnostic=GetPrivateProfileIntW(L"Diagnostics",L"WALLRUN_OBJECT_DIAGNOSTIC",1,path.c_str())==1;
 result.presence.enabled=GetPrivateProfileIntW(L"Diagnostics",L"REQUEST_PRESENCE_DIAGNOSTIC",0,path.c_str())==1;
 result.surface=GetPrivateProfileIntW(L"Diagnostics",L"SURFACE_PROBE_DIAGNOSTIC",0,path.c_str())==1;
 result.interval=std::clamp(GetPrivateProfileIntW(L"Diagnostics",L"ORIENTATION_INTERVAL_MS",100,path.c_str()),50u,5000u);
 msm2::writeLog("config=%ls ORIENTATION_DIAGNOSTIC=%u interval_ms=%u REFERENCE_AOB_AUDIT=%u REQUEST_PRESENCE_DIAGNOSTIC=%u",path.c_str(),unsigned(result.orientation),result.interval,unsigned(result.audit),unsigned(result.presence.enabled));
 return result;
}
unsigned markerEvents(ws::diag::MarkerKeys& keys){
 unsigned numbers=0;for(unsigned i=0;i<6;++i)if(GetAsyncKeyState('1'+i)&0x8000)numbers|=1u<<i;
 return keys.update(foreground(),numbers);
}
void run(){
 openLog();msm2::writeLog("WallSprint %s package_version=%s Planar Adhesion Diagnostics; scope=shared_orientation_sources_and_bounded_process_thread_watch path_b_override=1 third_path_override=0 hook_mode=build_scoped_verified_lifecycle",ws::versionLabel,ws::packageVersion);
 msm2::writeLog("LOG_FILE path=%ls filename_clock=host_local line_clock=UTC shared_logs_fallback=0",logSession.path().c_str());
 msm2::writeLog("marker_keys=1,2,3,4,5,6 modifier=NONE top_row_digits=true edge_triggered=true");
 bool targetConfirmed=buildIdentity();auto config=settings();bool ready=msm2::initialize(targetConfirmed,config.audit,config.hooks.enabled);
 msm2::writer::configure(config.planar,targetConfirmed&&ready);
 msm2::hooks::start(targetConfirmed,config.hooks);
 auto image=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));IMAGE_DOS_HEADER traceDos{};IMAGE_NT_HEADERS64 traceNt{};bool traceImage=msm2::readMemory(image,&traceDos,sizeof(traceDos))&&traceDos.e_magic==IMAGE_DOS_SIGNATURE&&traceDos.e_lfanew>0&&traceDos.e_lfanew<0x100000&&msm2::readMemory(image+traceDos.e_lfanew,&traceNt,sizeof(traceNt))&&traceNt.Signature==IMAGE_NT_SIGNATURE;
 msm2::request_presence::start(targetConfirmed,config.presence,image,traceImage?traceNt.OptionalHeader.SizeOfImage:0);
 msm2::trace::configure(config.trace,targetConfirmed&&ready&&traceImage&&msm2::hooks::observationPlanAuthenticated(),image,traceImage?traceNt.OptionalHeader.SizeOfImage:0);
 msm2::input::configure(config.input,targetConfirmed&&ready&&traceImage&&msm2::hooks::observationPlanAuthenticated(),image,traceImage?traceNt.OptionalHeader.SizeOfImage:0);
 msm2::reset_copy::configure(targetConfirmed&&ready&&msm2::input::authenticated()&&msm2::hooks::observationPlanAuthenticated(),image,traceImage?traceNt.OptionalHeader.SizeOfImage:0);
 msm2::camera_ref::configure(targetConfirmed&&ready&&traceImage&&msm2::hooks::observationPlanAuthenticated(),image,traceImage?traceNt.OptionalHeader.SizeOfImage:0);
 msm2::native_source::configure(config.source,targetConfirmed&&ready&&msm2::input::authenticated()&&msm2::hooks::observationPlanAuthenticated(),image,traceImage?traceNt.OptionalHeader.SizeOfImage:0,msm2::hooks::patchSnapshot());
 auto proofStatus=msm2::reset_copy::proofStatus();
 msm2::writeLog("ORIENTATION_ADMISSION exe_build_verified=%u path_a_writer_verified=%u path_b_writer_verified=%u path_b_caller_verified=%u path_b_map_verified=%u dual_source_admitted=%u",unsigned(targetConfirmed),unsigned(msm2::input::authenticated()),unsigned(proofStatus.writer),unsigned(proofStatus.caller),unsigned(proofStatus.map),unsigned(msm2::native_source::observationGuardsAuthenticated()));
 msm2::reset_trace::configure(targetConfirmed&&ready&&msm2::native_source::observationGuardsAuthenticated(),image,traceImage?traceNt.OptionalHeader.SizeOfImage:0,true,true);
 msm2::writeLog("surface_axis_verified=1 surface_sign_verified=1 plane_reference_verified=1 diagonal_surface_verified=1 source=prior_read_only_v01a9_A_E_validation scope=exact_build_planar_vertical NOT_formal_engine_field_names legacy_crawl_calibration_disabled=1");
 msm2::writeLog("surface_probe requested=%u effective=0 reason=unverified_query_ABI_no_game_call",unsigned(config.surface));
 msm2::writeLog("capabilities position=template rotation=row_axes_validated_with_sanity_check velocity=position_difference automatic_wallrun=complete_hook_set_guarded contact=unavailable");
 msm2::writeLog("WallCrawl=Unknown Ground=Unknown Air=Unknown; WallRun uses verified lifecycle only, user markers DO NOT change automatic state");
 msm2::writeLog("component_diagnostic=legacy_linear_enumeration_REMOVED reason=layout_unverified; reference_AOB_audit provides lookup candidates, no component pointers cached");
 bool debug=config.planar.debug,f8=false,f9=false,f10=false,f11=false,f12=false;ws::diag::MarkerKeys keys;ws::diag::History history;
 ULONGLONG lastSample=0,lastLog=0,lastOrientation=0;std::uint64_t id=0;
 msm2::Snapshot recent{};ws::diag::Motion recentMotion{};bool recentAvailable=false;
 // Frequent key polling; game memory reads remain interval-bound or explicit snapshots.
 while(WaitForSingleObject(stopEvent,10)==WAIT_TIMEOUT){
  watchPlayerSettings();
  msm2::request_presence::tick();
  if(pressed(VK_F8,f8)){msm2::request_presence::closeCapture("F8_kill_switch");msm2::request_presence::stop("F8_kill_switch");msm2::native_source::kill("F8_kill_switch","shutdown");msm2::reset_trace::kill();msm2::trace::kill();msm2::input::kill();msm2::writer::kill("kill_switch_F8");msm2::camera_ref::kill();msm2::writeLog("F8 ORIENTATION_TRACE_STOP=1 ALL_WRITES_DISABLED=1 REQUEST_PRESENCE_CAPTURE_CLOSED=1 latched_until_restart=1");}
  if(pressed(VK_F11,f11))msm2::request_presence::armNextGround();
  if(pressed(VK_F12,f12))msm2::request_presence::armNextWallRun();
  auto ownershipContext=msm2::hooks::context(GetTickCount64());
  auto observationStatus=msm2::hooks::observationPlanStatus();
  msm2::hooks::reportObservationPlanStatus(observationStatus);
  bool sourceGuards=msm2::native_source::workerGuards(ownershipContext,observationStatus);
  msm2::trace::tick(msm2::hooks::context(GetTickCount64()),msm2::hooks::nativeThreadId(),msm2::hooks::exitReason());
  msm2::trace::drainLogs();
  msm2::input::tick(ownershipContext,msm2::hooks::exitReason(),observationStatus.sourceIntegrity());
  msm2::input::drainLogs();
  if(sourceGuards&&!msm2::input::authenticated()){msm2::native_source::kill("worker_input_auth_lost","worker",&ownershipContext);sourceGuards=false;}
  msm2::native_source::tick(ownershipContext,msm2::hooks::exitReason(),sourceGuards);
  msm2::native_source::drainLogs();
  msm2::writer::drainLogs();
  if(pressed(VK_F9,f9)){msm2::writeLog("F9 telemetry stop; all WallSprint writes stopping");break;}
  bool dump=pressed(VK_F10,f10);unsigned markers=markerEvents(keys);auto now=GetTickCount64();
  msm2::camera_ref::diagnosticPoll();
  if(msm2::camera_ref::wrapTickDue()){msm2::Snapshot turn{};if(ready&&msm2::sample(turn))msm2::camera_ref::wrapTick(turn,recentMotion);}
  if(!markers&&!dump&&now-lastSample<100&&(!config.orientation||now-lastOrientation<config.interval)){msm2::hooks::drain(recentAvailable?&recent:nullptr,recentMotion,lastSample);continue;}
  lastSample=now;++id;msm2::Snapshot sample{};bool available=ready&&msm2::sample(sample);
  auto motion=history.update(available,sample.hero,sample.transform,{sample.position[0],sample.position[1],sample.position[2]},now);
  recent=sample;recentMotion=motion;recentAvailable=available;
  {float sx=0,sy=0;bool stick=msm2::writer::readStickInput(sx,sy);msm2::camera_ref::tick(sample,motion,available,sx,sy,stick);}
  msm2::hooks::drain(available?&sample:nullptr,motion,now);
  if(motion.changed){
   msm2::writeLog("Hero/Transform identity changed available=%u hero=0x%llx transform=0x%llx hero_epoch=%llu; cache_reset=(transform,components,wallrun_observation,surface_query,velocity) wallrun_reset=Hero_or_Transform_changed",unsigned(available),static_cast<unsigned long long>(available?sample.hero:0),static_cast<unsigned long long>(available?sample.transform:0),static_cast<unsigned long long>(motion.epoch));
  }
  if(debug&&(now-lastLog>=500||motion.changed)){
   if(available){
    auto axes=ws::diag::actorAxes(sample.prefix);
    msm2::writeLog("Actor axes valid=%u Right=(%.6f,%.6f,%.6f) Up=(%.6f,%.6f,%.6f) Forward=(%.6f,%.6f,%.6f) worldUp=(0,1,0)",unsigned(axes.valid),axes.right.x,axes.right.y,axes.right.z,axes.up.x,axes.up.y,axes.up.z,axes.forward.x,axes.forward.y,axes.forward.z);
    msm2::writeLog("non_wallrun_state=Unknown WallSprint=%s sample_id=%llu hero=0x%llx transform=0x%llx position=(%.5f,%.5f,%.5f) yaw_scalar_template=%.6f",msm2::native_source::active()?"native_source_active":"inactive",static_cast<unsigned long long>(id),static_cast<unsigned long long>(sample.hero),static_cast<unsigned long long>(sample.transform),sample.position[0],sample.position[1],sample.position[2],sample.yaw);
    if(motion.valid)msm2::writeLog("velocity_estimate=(%.5f,%.5f,%.5f) source=position_difference NOT_physics_velocity",motion.velocity.x,motion.velocity.y,motion.velocity.z);else msm2::writeLog("velocity_estimate=unavailable_or_discontinuous NOT_physics_velocity");
   }else msm2::writeLog("Hero unavailable; resolver=%s; state=Unknown; no stale pointer retained",ready?"resolved":"disabled");
   msm2::hooks::logState(now);lastLog=now;
  }
  for(unsigned i=0;i<6;++i)if(markers&(1u<<i))msm2::dumpDiagnostic(available?&sample:nullptr,motion,now,id,ws::diag::markers[i]);
  if(dump)msm2::dumpDiagnostic(available?&sample:nullptr,motion,now,id,"F10_DUMP");
  if(config.orientation&&now-lastOrientation>=config.interval){
   // Reset the schedule even while F8 logging is paused; no busy polling.
   if(debug&&!markers&&!dump)msm2::dumpDiagnostic(available?&sample:nullptr,motion,now,id,"ORIENTATION_INTERVAL");
   lastOrientation=now;
  }
 }
 msm2::request_presence::stop("TelemetryStopped");
 msm2::reset_trace::stop();msm2::native_source::stop();msm2::reset_copy::stop();msm2::camera_ref::stop();msm2::input::stop();msm2::trace::stop();
 msm2::hooks::stop();
 msm2::writeLog("WallSprint exited reason=TelemetryStopped future_writes_disabled=1 no_forced_ground_restore=1");
 closeLog();
}
DWORD WINAPI worker(void*){
 try{run();}catch(const std::exception& e){msm2::request_presence::stop("exception");msm2::reset_trace::stop();msm2::native_source::stop();msm2::reset_copy::stop();msm2::camera_ref::stop();msm2::input::stop();msm2::trace::stop();msm2::hooks::stop();msm2::writeLog("exception=%s; telemetry stopped; game overrides=none",e.what());closeLog();}catch(...){msm2::request_presence::stop("exception_unknown");msm2::reset_trace::stop();msm2::native_source::stop();msm2::reset_copy::stop();msm2::camera_ref::stop();msm2::input::stop();msm2::trace::stop();msm2::hooks::stop();msm2::writeLog("exception=unknown; telemetry stopped; game overrides=none");closeLog();}
 auto self=instance;FreeLibraryAndExitThread(self,0);
}
}
namespace msm2 {
void writeLog(const char* format,...){
 char body[4096]{};va_list args;va_start(args,format);vsnprintf(body,sizeof(body),format,args);va_end(args);
 SYSTEMTIME time{};GetSystemTime(&time);char line[4352]{};
 int n=snprintf(line,sizeof(line),"%04u-%02u-%02uT%02u:%02u:%02u.%03uZ %s\r\n",time.wYear,time.wMonth,time.wDay,time.wHour,time.wMinute,time.wSecond,time.wMilliseconds,body);
 if(n<=0)return;
 DWORD bytes=static_cast<DWORD>(n<static_cast<int>(sizeof(line))?n:sizeof(line)-1);
 AcquireSRWLockExclusive(&logLock);if(logFile!=INVALID_HANDLE_VALUE){DWORD written;WriteFile(logFile,line,bytes,&written,nullptr);}OutputDebugStringA(line);ReleaseSRWLockExclusive(&logLock);
}
}
extern "C" __declspec(dllexport) void script_enable(){
 AcquireSRWLockExclusive(&lifecycle);
 if(workerHandle&&WaitForSingleObject(workerHandle,0)==WAIT_TIMEOUT){ReleaseSRWLockExclusive(&lifecycle);return;}
 if(workerHandle){CloseHandle(workerHandle);workerHandle=nullptr;}if(stopEvent){CloseHandle(stopEvent);stopEvent=nullptr;}
 HMODULE self=nullptr;
 if(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(&script_enable),&self)){
  stopEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);
  if(stopEvent)workerHandle=CreateThread(nullptr,0,worker,nullptr,0,&workerId);
  if(!workerHandle){if(stopEvent){CloseHandle(stopEvent);stopEvent=nullptr;}FreeLibrary(self);}
 }
 ReleaseSRWLockExclusive(&lifecycle);
}
extern "C" __declspec(dllexport) void script_disable(){
 msm2::request_presence::closeCapture("script_disable");
 msm2::native_source::kill("script_stop","shutdown");msm2::reset_trace::kill();msm2::trace::kill();msm2::input::kill();
 msm2::writer::kill("script_disable");
 AcquireSRWLockExclusive(&lifecycle);if(stopEvent)SetEvent(stopEvent);
 if(workerHandle&&GetCurrentThreadId()!=workerId){WaitForSingleObject(workerHandle,INFINITE);CloseHandle(workerHandle);workerHandle=nullptr;if(stopEvent){CloseHandle(stopEvent);stopEvent=nullptr;}}
 ReleaseSRWLockExclusive(&lifecycle);
}
BOOL WINAPI DllMain(HMODULE module,DWORD reason,LPVOID){
 if(reason==DLL_PROCESS_ATTACH)instance=module;
 // No waiting, file I/O, SDK calls, or hook work under the loader lock.
 return TRUE;
}