#ifdef __APPLE__
#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>
#include <vector>
#include <cmath>
#include <cstdio>
#include <cstring>
static OSStatus input(void*,AudioUnitRenderActionFlags*,const AudioTimeStamp* t,UInt32,UInt32 frames,AudioBufferList* data){for(UInt32 c=0;c<data->mNumberBuffers;++c){auto* out=(float*)data->mBuffers[c].mData;for(UInt32 i=0;i<frames;++i)out[i]=.15f*std::sin((t->mSampleTime+i)*6.28318530718*220/48000);}return noErr;}
int main(int argc,char**argv){if(argc!=2)return 2;AudioComponentDescription any{};if(!AudioComponentFindNext(nullptr,&any)){puts("SKIP: system AudioComponent catalogue unavailable; desktop host validation pending.");return 77;}
 int checks=0,fails=0;auto check=[&](bool ok,const char*msg){++checks;printf("%s %s\n",ok?"PASS":"FAIL",msg);fails+=!ok;};
 CFStringRef path=CFStringCreateWithCString(nullptr,argv[1],kCFStringEncodingUTF8);auto url=CFURLCreateWithFileSystemPath(nullptr,path,kCFURLPOSIXPathStyle,true);auto bundle=CFBundleCreate(nullptr,url);check(bundle&&CFBundleLoadExecutable(bundle),"load native AU bundle");if(!bundle)return 3;
 auto components=(CFArrayRef)CFBundleGetValueForInfoDictionaryKey(bundle,CFSTR("AudioComponents"));auto meta=(CFDictionaryRef)CFArrayGetValueAtIndex(components,0);auto get=[&](CFStringRef key){return (CFStringRef)CFDictionaryGetValue(meta,key);};auto four=[&](CFStringRef key){char s[16]{};CFStringGetCString(get(key),s,16,kCFStringEncodingUTF8);UInt32 v=0;for(int i=0;i<4;++i)v=(v<<8)|(unsigned char)s[i];return v;};
 auto factory=(AudioComponentFactoryFunction)CFBundleGetFunctionPointerForName(bundle,get(CFSTR("factoryFunction")));check(factory,"find native factory");if(!factory)return 4;
 AudioComponentDescription desc{};desc.componentType=four(CFSTR("type"));desc.componentSubType=four(CFSTR("subtype"));desc.componentManufacturer=four(CFSTR("manufacturer"));auto comp=AudioComponentRegister(&desc,get(CFSTR("name")),256,factory);AudioUnit unit=nullptr;check(comp&&AudioComponentInstanceNew(comp,&unit)==noErr,"instantiate AU wrapper");if(!unit)return 5;
 AudioStreamBasicDescription fmt{};fmt.mSampleRate=48000;fmt.mFormatID=kAudioFormatLinearPCM;fmt.mFormatFlags=kAudioFormatFlagIsFloat|kAudioFormatFlagIsPacked|kAudioFormatFlagIsNonInterleaved;fmt.mBytesPerPacket=4;fmt.mFramesPerPacket=1;fmt.mBytesPerFrame=4;fmt.mChannelsPerFrame=2;fmt.mBitsPerChannel=32;
 check(AudioUnitSetProperty(unit,kAudioUnitProperty_StreamFormat,kAudioUnitScope_Output,0,&fmt,sizeof(fmt))==noErr,"configure stereo output");UInt32 frames=256;AudioUnitSetProperty(unit,kAudioUnitProperty_MaximumFramesPerSlice,kAudioUnitScope_Global,0,&frames,sizeof(frames));check(AudioUnitInitialize(unit)==noErr,"initialize AU");
 UInt32 bytes=0;Boolean writable=false;AudioUnitGetPropertyInfo(unit,kAudioUnitProperty_ParameterList,kAudioUnitScope_Global,0,&bytes,&writable);std::vector<AudioUnitParameterID> ids(bytes/4);AudioUnitGetProperty(unit,kAudioUnitProperty_ParameterList,kAudioUnitScope_Global,0,ids.data(),&bytes);check(ids.size()>100,"wrapper exposes synth and sequencer parameters");
 struct Buffers{UInt32 number;AudioBuffer buffer[2];} list;list.number=2;std::vector<float>L(256),R(256);list.buffer[0]={1,1024,L.data()};list.buffer[1]={1,1024,R.data()};AudioTimeStamp t{};t.mFlags=kAudioTimeStampSampleTimeValid;
 MusicDeviceMIDIEvent(unit,0x90,60,100,0);double energy=0;bool finite=true;bool rendered=true;
 for(int b=0;b<100;++b){AudioUnitRenderActionFlags flags=0;rendered=rendered&&AudioUnitRender(unit,&flags,&t,0,256,(AudioBufferList*)&list)==noErr;t.mSampleTime+=256;for(float x:L){energy+=x*x;finite=finite&&std::isfinite(x);}}
 check(rendered,"render native AU blocks");check(finite&&energy>.001,"native synth emits finite audio");
 AudioUnitUninitialize(unit);AudioComponentInstanceDispose(unit);CFRelease(bundle);CFRelease(url);CFRelease(path);printf("AU SMOKE: %d checks, %d failures\n",checks,fails);return fails?1:0;}
#endif
