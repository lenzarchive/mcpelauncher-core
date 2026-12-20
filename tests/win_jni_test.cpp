#include <mcpelauncher/win32_jni.h>
#include <cstdio>
#include <cstring>
using namespace win32jni;
using shim::abi::sysv_va;

static std::vector<jvalue> SHIM_SYSV_ABI vf(const char* sig, ...) {
    __builtin_sysv_va_list ap;
    __builtin_sysv_va_start(ap, sig);
    auto r = jvaluesFromSysv(reinterpret_cast<sysv_va*>(ap), sig);
    __builtin_sysv_va_end(ap);
    return r;
}
static long long SHIM_SYSV_ABI sum8(long long a,long long b,long long c,long long d,long long e,long long f,long long g,long long h){ return a+2*b+3*c+4*d+5*e+6*f+7*g+8*h; }
static double SHIM_SYSV_ABI mixf(double x, float y, int z, double w){ return x*100 + y*10 + z + w/10; }
static JNIEnv* gEnv; static JNIEnv* seenEnv; static void* seenThis;
static jint SHIM_SYSV_ABI nat(JNIEnv* env, jobject thiz, jint a, jdouble d, jfloat f, jlong j){ seenEnv=env; seenThis=thiz; return a + (jint)d*10 + (jint)f*100 + (jint)j*1000; }
static jfloat SHIM_SYSV_ABI natf(JNIEnv*, jobject, jfloat a, jfloat b){ return a*b; }
static jdouble SHIM_SYSV_ABI natd(JNIEnv*, jobject, jint a, jdouble b){ return a+b; }
static void SHIM_SYSV_ABI natv(JNIEnv*, jobject){ }
static void* seenVm; static uint64_t seenReserved=7; static int unloadCalls;
static jint SHIM_SYSV_ABI onload(JavaVM* vm, void* reserved){ seenVm=vm; seenReserved=(uint64_t)reserved; return 0x10006; }
static void SHIM_SYSV_ABI onunload(JavaVM* vm, void* reserved){ unloadCalls += (vm==seenVm && reserved==nullptr); }
int main(){
  int fails=0;
  auto chk=[&](bool ok,const char* n){ printf("%s %s\n", ok?"TESTOK":"TESTFAIL", n); fflush(stdout); if(!ok) fails++; };
  int a1=1,a2=2;
  auto v=vf("(ZBCSIJFDLjava/lang/String;[I)V",1,-2,65,-4,5,(long long)1<<40,1.5,2.25,(void*)&a1,(void*)&a2);
  chk(v.size()==10,"count");
  chk(v[0].z==1&&v[1].b==-2&&v[2].c==65&&v[3].s==-4&&v[4].i==5,"small ints");
  chk(v[5].j==((long long)1<<40),"long");
  chk(v[6].f==1.5f&&v[7].d==2.25,"fp");
  chk(v[8].l==(jobject)&a1&&v[9].l==(jobject)&a2,"objects");
  auto many=vf("(IIIIIIIIDDDDDDDDDD)V",1,2,3,4,5,6,7,8,1.0,2.0,3.0,4.0,5.0,6.0,7.0,8.0,9.0,10.0);
  chk(many.size()==18&&many[7].i==8&&many[16].d==9.0&&many[17].d==10.0,"overflow regs and stack");
  SysvArgs s; for(int i=1;i<=8;i++) s.pushGp(i);
  chk(!s.overflow&&callSysvInt((void*)sum8,s)==(uint64_t)sum8(1,2,3,4,5,6,7,8),"sysv int with stack");
  SysvArgs m; double x=1.5; float y=2.5f; uint64_t bx,by=0; memcpy(&bx,&x,8); memcpy(&by,&y,4); double w=7.0; uint64_t bw; memcpy(&bw,&w,8);
  m.pushFp(bx); m.pushFp(by); m.pushGp(3); m.pushFp(bw);
  chk(callSysvFp((void*)mixf,m)==mixf(1.5,2.5f,3,7.0),"sysv fp mixed");
  std::string kinds; char ret;
  chk(parseNativeSignature("(I[[JLa/b;D)[Ljava/lang/String;",kinds,ret)&&kinds=="ILLD"&&ret=='L',"parse sig");
  chk(parseNativeSignature("()V",kinds,ret)&&kinds.empty()&&ret=='V',"parse void");
  chk(!parseNativeSignature("I)V",kinds,ret),"parse bad");
  static const JNINativeInterface fakeTable{};
  static JNIEnv fakeEnv; fakeEnv.functions=&fakeTable; gEnv=&fakeEnv;
  JNIEnv* wenv=wrapEnv(gEnv);
  chk(wenv!=gEnv&&wenv==wrapEnv(gEnv)&&unwrapEnv(wenv)==gEnv,"wrap env cache");
  {
    NativeCtx ctx{(void*)nat,"IDFJ",'I'};
    shim::abi::stub_ctx sc{nullptr,&ctx};
    shim::abi::ms_regs r{}; float f=3.0f; uint64_t fb=0; memcpy(&fb,&f,4);
    uint64_t st[2]={fb,7}; double d=4.0; uint64_t db; memcpy(&db,&d,8);
    r.gp[0]=(uint64_t)gEnv; r.gp[1]=(uint64_t)0x1234; r.gp[2]=5; r.fp[3]=db; r.stack=st;
    nativeDispatch(&sc,&r);
    chk((int)r.ret_gp==5+40+300+7000&&seenEnv==wenv&&seenThis==(void*)0x1234,"native dispatch int");
  }
  {
    NativeCtx ctx{(void*)natf,"FF",'F'}; shim::abi::stub_ctx sc{nullptr,&ctx};
    shim::abi::ms_regs r{}; float a=1.5f,b=4.0f; memcpy(&r.fp[2],&a,4); memcpy(&r.fp[3],&b,4); r.gp[0]=(uint64_t)gEnv;
    nativeDispatch(&sc,&r); float o; memcpy(&o,&r.ret_fp,4); chk(o==6.0f,"native dispatch float");
  }
  {
    NativeCtx ctx{(void*)natd,"ID",'D'}; shim::abi::stub_ctx sc{nullptr,&ctx};
    shim::abi::ms_regs r{}; double b=0.5; r.gp[0]=(uint64_t)gEnv; r.gp[2]=2; memcpy(&r.fp[3],&b,8);
    nativeDispatch(&sc,&r); double o; memcpy(&o,&r.ret_fp,8); chk(o==2.5,"native dispatch double");
  }
  {
    NativeCtx ctx{(void*)natv,"",'V'}; shim::abi::stub_ctx sc{nullptr,&ctx};
    shim::abi::ms_regs r{}; r.gp[0]=(uint64_t)gEnv; nativeDispatch(&sc,&r); chk(true,"native dispatch void");
  }
  {
    static const JNIInvokeInterface fakeVmTable{};
    static JavaVM fakeVm; fakeVm.functions=&fakeVmTable;
    JavaVM* wvm=wrapVm(&fakeVm);
    auto ol=(jint(*)(JavaVM*,void*))wrapJniSymbol("JNI_OnLoad",(void*)onload);
    chk(ol!=(void*)onload&&ol(&fakeVm,nullptr)==0x10006&&seenVm==wvm&&seenVm!=&fakeVm&&seenReserved==0,"jni onload wrapped");
    auto ou=(void(*)(JavaVM*,void*))wrapJniSymbol("JNI_OnUnload_x",(void*)onunload);
    ou(&fakeVm,nullptr);
    chk(unloadCalls==1,"jni onunload wrapped");
    chk(wrapJniSymbol("Other",(void*)onload)==(void*)onload&&wrapJniSymbol("JNI_OnLoad",nullptr)==nullptr,"other symbols untouched");
  }
  chk(wrapNativeMethod((void*)natv,"()V")==(void*)natv&&wrapNativeMethod(nullptr,"()V")==nullptr&&wrapNativeMethod((void*)natv,"bad")==(void*)natv,"wrapNativeMethod passthrough");
  {
    int tag=0;
    chk(callGuest((void*)sum8,1,2,3,4,5,6,7,8)==(uint64_t)sum8(1,2,3,4,5,6,7,8),"callGuest ints");
    chk(callGuest((void*)onload,(JavaVM*)&tag,0)==0x10006&&seenVm==&tag,"callGuest pointer");
    chk(callGuest((void*)sum8,-1,0,0,0,0,0,0,0)==(uint64_t)sum8(-1,0,0,0,0,0,0,0),"callGuest negative int");
  }
  printf("%s fails=%d\n",fails?"TESTFAIL":"TESTOK",fails); return fails;
}
