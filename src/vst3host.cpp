// SPDX-License-Identifier: MIT
#include "vst3host.h"
#include <QDir>
#include <QCoreApplication>
#include <QMutex>
#include <QMutexLocker>
#include <QLibrary>
#include <QDirIterator>

#ifdef EOP_HAVE_VST3_SDK
#define INIT_CLASS_IID
#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/vsttypes.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivsthostapplication.h"
using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {
class HostApp : public IHostApplication {
public:
    tresult PLUGIN_API queryInterface(const TUID iid, void** obj) override {
        if (iid == IHostApplication::iid && obj) { addRef(); *(void**)obj = this; return kResultTrue; }
        return kNoInterface;
    }
    uint32 addRef() override { return ++m_ref; }
    uint32 release() override { return m_ref==0?1:--m_ref; }
    tresult PLUGIN_API getName(String128 name) override {
        const char* s="EveryonePiano Linux"; int i=0; while(s[i] && i<127){ name[i]=s[i]; i++; } name[i]=0; return kResultOk;
    }
    tresult PLUGIN_API createInstance(TUID, TUID, void**) override { return kResultFalse; }
private:
    uint32 m_ref=1;
};

class EventList : public IEventList {
public:
    tresult PLUGIN_API queryInterface(const TUID iid, void** obj) override {
        if (iid == IEventList::iid && obj) { addRef(); *(void**)obj = this; return kResultTrue; }
        return kNoInterface;
    }
    uint32 addRef() override { return ++m_ref; }
    uint32 release() override { return m_ref==0?1:--m_ref; }
    int32 PLUGIN_API getEventCount() override { return (int32)m_events.size(); }
    tresult PLUGIN_API getEvent(int32 index, Event& e) override {
        if(index<0||index>=(int32)m_events.size()) return kInvalidArgument;
        e=m_events[index]; return kResultOk;
    }
    tresult PLUGIN_API addEvent(Event& e) override { m_events.push_back(e); return kResultOk; }
    void clear(){ m_events.clear(); }
private:
    uint32 m_ref=1;
    std::vector<Event> m_events;
};
struct Impl {
    QLibrary lib;
    IPluginFactory* factory=nullptr;
    IAudioProcessor* proc=nullptr;
    IComponent* comp=nullptr;
    IEditController* ctrl=nullptr;
    HostApp host;
    EventList inputs;
    QMutex mutex;
    std::vector<float> inL,inR,outL,outR;
    float* inPtrs[2]={}; float* outPtrs[2]={};
};
}
#endif

Vst3Host::Vst3Host(QObject *parent):QObject(parent){}
bool Vst3Host::hasSdk() const{
#ifdef EOP_HAVE_VST3_SDK
    return true;
#else
    return false;
#endif
}
QString Vst3Host::sdkPath() const{ return QStringLiteral("third_party/vst3_sdk"); }

bool Vst3Host::loadPlugin(const QString &bundlePath, QString *error){
    unload();
#ifdef EOP_HAVE_VST3_SDK
    QString soPath;
    auto it = QDirIterator(bundlePath, {"*.so"}, QDir::Files, QDirIterator::Subdirectories);
    while(it.hasNext()){ soPath = it.next(); break; }
    if(soPath.isEmpty() && bundlePath.endsWith(".so")) soPath=bundlePath;
    if(soPath.isEmpty()){ if(error) *error="No .so in bundle: "+bundlePath; return false; }
    auto *imp=new Impl;
    imp->lib.setFileName(soPath);
    if(!imp->lib.load()){ if(error) *error=imp->lib.errorString(); delete imp; return false; }
    using FactoryFn = IPluginFactory* (*)();
    auto fn = reinterpret_cast<FactoryFn>(imp->lib.resolve("GetPluginFactory"));
    if(!fn){ if(error) *error="No GetPluginFactory"; delete imp; return false; }
    imp->factory = fn();
    if(!imp->factory){ if(error) *error="Factory null"; delete imp; return false; }
    if(imp->factory->countClasses()==0){ if(error) *error="No classes"; delete imp; return false; }
    PClassInfo info{};
    if(imp->factory->getClassInfo(0,&info)!=kResultOk){ if(error) *error="getClassInfo failed"; delete imp; return false; }
    void* unkPtr=nullptr;
    if(imp->factory->createInstance(info.cid, IComponent::iid, &unkPtr)!=kResultOk || !unkPtr){
        if(error) *error="createInstance failed"; delete imp; return false;
    }
    FUnknown* unk = static_cast<FUnknown*>(unkPtr);
    // Query interfaces from the created component
    if(unk->queryInterface(IComponent::iid, (void**)&imp->comp)!=kResultOk || !imp->comp){ if(error) *error="Not a component"; delete imp; return false; }
    if(unk->queryInterface(IAudioProcessor::iid, (void**)&imp->proc)!=kResultOk){ imp->proc=nullptr; }
    // Initialize component with host
    if(imp->comp->initialize(&imp->host)!=kResultOk){ if(error) *error="Component initialize failed"; delete imp; return false; }
    if(imp->proc){
        ProcessSetup setup{}; setup.processMode=kRealtime; setup.symbolicSampleSize=kSample32; setup.sampleRate=48000; setup.maxSamplesPerBlock=256;
        imp->proc->setupProcessing(setup);
        // Stereo bus arrangements
        SpeakerArrangement inArr = SpeakerArr::kStereo;
        SpeakerArrangement outArr = SpeakerArr::kStereo;
        imp->proc->setBusArrangements(&inArr,1,&outArr,1);
        imp->comp->setActive(true);
        imp->proc->setProcessing(true);
    } else {
        imp->comp->setActive(true);
    }
    if(unk->queryInterface(IEditController::iid, (void**)&imp->ctrl)!=kResultOk) imp->ctrl=nullptr;
    impl=imp; m_loaded=bundlePath; m_activeName=soPath; m_active=true;
    return true;
#else
    if(error) *error = QStringLiteral("VST3 SDK not built in. Rebuild with -DEOP_ENABLE_VST3=ON");
    m_loaded=bundlePath; (void)error;
    return false;
#endif
}
void Vst3Host::unload(){
    m_active=false; m_activeName.clear();
#ifdef EOP_HAVE_VST3_SDK
    if(impl){ auto *imp=(Impl*)impl;
        if(imp->proc){ imp->proc->setProcessing(false); }
        if(imp->comp){ imp->comp->setActive(false); imp->comp->release(); }
        if(imp->proc) imp->proc->release();
        if(imp->ctrl) imp->ctrl->release();
        if(imp->factory) imp->factory->release();
        imp->lib.unload(); delete imp; impl=nullptr;
    }
#endif
    m_loaded.clear();
}
bool Vst3Host::isLoaded() const{ return !m_loaded.isEmpty(); }
QString Vst3Host::loadedName() const{ return m_loaded; }
void Vst3Host::process(float *stereo, int frames, int sampleRate){
    if(!m_active) return;
#ifdef EOP_HAVE_VST3_SDK
    (void)sampleRate;
    if(!impl||!stereo||frames<=0) return;
    auto *imp=(Impl*)impl; QMutexLocker l(&imp->mutex);
    if(!imp->proc) return;
    imp->inL.resize(frames); imp->inR.resize(frames); imp->outL.resize(frames); imp->outR.resize(frames);
    for(int i=0;i<frames;i++){ imp->inL[i]=stereo[i*2]; imp->inR[i]=stereo[i*2+1]; }
    imp->inPtrs[0]=imp->inL.data(); imp->inPtrs[1]=imp->inR.data();
    imp->outPtrs[0]=imp->outL.data(); imp->outPtrs[1]=imp->outR.data();
    AudioBusBuffers inBuf; inBuf.numChannels=2; inBuf.channelBuffers32=imp->inPtrs; inBuf.silenceFlags=0;
    AudioBusBuffers outBuf; outBuf.numChannels=2; outBuf.channelBuffers32=imp->outPtrs; outBuf.silenceFlags=0;
    ProcessData data; data.processMode=kRealtime; data.symbolicSampleSize=kSample32; data.numSamples=frames;
    data.numInputs=1; data.numOutputs=1; data.inputs=&inBuf; data.outputs=&outBuf; data.inputEvents=&imp->inputs;
    imp->proc->process(data);
    for(int i=0;i<frames;i++){ stereo[i*2]=imp->outL[i]; stereo[i*2+1]=imp->outR[i]; }
    imp->inputs.clear();
#endif
}
void Vst3Host::noteOn(int midiNote, int vel){
#ifdef EOP_HAVE_VST3_SDK
    if(!impl) return; auto *imp=(Impl*)impl; QMutexLocker l(&imp->mutex);
    Event e{Event::kNoteOnEvent,0,0,0,0,0,0,0,0,0,0}; e.noteOn.channel=0; e.noteOn.pitch=midiNote; e.noteOn.velocity=vel/127.f; imp->inputs.addEvent(e);
#endif
}
void Vst3Host::noteOff(int midiNote){
#ifdef EOP_HAVE_VST3_SDK
    if(!impl) return; auto *imp=(Impl*)impl; QMutexLocker l(&imp->mutex);
    Event e{Event::kNoteOffEvent,0,0,0,0,0,0,0,0,0,0}; e.noteOff.channel=0; e.noteOff.pitch=midiNote; e.noteOff.velocity=0; imp->inputs.addEvent(e);
#endif
}

bool Vst3Host::isActive() const { return m_active; }
QString Vst3Host::activePluginName() const { return m_activeName; }
void Vst3Host::setActive(bool on)
{
    m_active = on;
#ifdef EOP_HAVE_VST3_SDK
    if(!impl) return;
    auto *imp = (Impl*)impl;
    QMutexLocker l(&imp->mutex);
    if(imp->proc){
        imp->proc->setProcessing(on);
    }
    if(imp->comp){
        imp->comp->setActive(on);
    }
#endif
}
