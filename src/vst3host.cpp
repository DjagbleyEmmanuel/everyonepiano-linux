// SPDX-License-Identifier: MIT
#include "vst3host.h"
#include <QDir>
#include <QCoreApplication>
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
        if (!obj) return kInvalidArgument;
        if (iid == FUnknown::iid || iid == IHostApplication::iid) {
            addRef(); *obj = this; return kResultTrue;
        }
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
        if (!obj) return kInvalidArgument;
        if (iid == FUnknown::iid || iid == IEventList::iid) {
            addRef(); *obj = this; return kResultTrue;
        }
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
    int sampleRate=48000;
    std::vector<float> inL,inR,outL,outR;
    float* inPtrs[2]={}; float* outPtrs[2]={};
};
}
#endif

Vst3Host::Vst3Host(QObject *parent):QObject(parent){}
Vst3Host::~Vst3Host(){ unload(); }

bool Vst3Host::hasSdk() const{
#ifdef EOP_HAVE_VST3_SDK
    return true;
#else
    return false;
#endif
}
QString Vst3Host::sdkPath() const{ return QStringLiteral("third_party/vst3_sdk"); }

bool Vst3Host::loadPlugin(const QString &bundlePath, QString *error){
    unload();                       // takes m_lock itself
    QMutexLocker lock(&m_lock);     // whole load serialized against render thread

#ifdef EOP_HAVE_VST3_SDK
    QString soPath;
    auto it = QDirIterator(bundlePath, {"*.so"}, QDir::Files, QDirIterator::Subdirectories);
    while(it.hasNext()){ soPath = it.next(); break; }
    if(soPath.isEmpty() && bundlePath.endsWith(".so")) soPath=bundlePath;
    if(soPath.isEmpty()){ if(error) *error="No .so in bundle: "+bundlePath; return false; }

    auto *imp=new Impl;
    imp->sampleRate = m_sampleRate.load(std::memory_order_relaxed);
    imp->lib.setFileName(soPath);
    auto releaseAndDelete = [&]() {
        if(imp->comp) imp->comp->release();
        if(imp->proc) imp->proc->release();
        if(imp->ctrl) imp->ctrl->release();
        if(imp->factory) imp->factory->release();
        delete imp;
    };
    if(!imp->lib.load()){ if(error) *error=imp->lib.errorString(); delete imp; return false; }
    using FactoryFn = IPluginFactory* (*)();
    auto fn = reinterpret_cast<FactoryFn>(imp->lib.resolve("GetPluginFactory"));
    if(!fn){ if(error) *error="No GetPluginFactory"; delete imp; return false; }
    imp->factory = fn();
    if(!imp->factory){ if(error) *error="Factory null"; delete imp; return false; }
    if(imp->factory->countClasses()==0){ if(error) *error="No classes"; releaseAndDelete(); return false; }
    PClassInfo info{};
    if(imp->factory->getClassInfo(0,&info)!=kResultOk){ if(error) *error="getClassInfo failed"; releaseAndDelete(); return false; }
    void* unkPtr=nullptr;
    if(imp->factory->createInstance(info.cid, IComponent::iid, &unkPtr)!=kResultOk || !unkPtr){
        if(error) *error="createInstance failed"; releaseAndDelete(); return false;
    }
    FUnknown* unk = static_cast<FUnknown*>(unkPtr);

    // Query interfaces (each add-refs); release the original reference once done.
    auto query = [&](const FIDString iid, void **out) -> bool {
        if(unk->queryInterface(iid, out)!=kResultOk || !*out) return false;
        return true;
    };
    if(!query(IComponent::iid, (void**)&imp->comp)) {
        if(error) *error="Not a component";
        unk->release(); releaseAndDelete(); return false;
    }
    query(IAudioProcessor::iid, (void**)&imp->proc);
    query(IEditController::iid, (void**)&imp->ctrl);
    unk->release();   // balanced: comp/proc/ctrl keep the object alive

    if(imp->comp->initialize(&imp->host)!=kResultOk){
        if(error) *error="Component initialize failed";
        releaseAndDelete(); return false;
    }
    if(imp->proc){
        ProcessSetup setup{};
        setup.processMode=kRealtime;
        setup.symbolicSampleSize=kSample32;
        setup.sampleRate=imp->sampleRate;
        setup.maxSamplesPerBlock=256;
        imp->proc->setupProcessing(setup);
        SpeakerArrangement inArr = SpeakerArr::kStereo;
        SpeakerArrangement outArr = SpeakerArr::kStereo;
        imp->proc->setBusArrangements(&inArr,1,&outArr,1);
        imp->comp->setActive(true);
        imp->proc->setProcessing(true);
    } else {
        imp->comp->setActive(true);
    }
    impl=imp;
    m_loaded=bundlePath;
    m_activeName=soPath;
    m_active=true;
    return true;
#else
    if(error) *error = QStringLiteral("VST3 SDK not built in. Rebuild with -DEOP_ENABLE_VST3=ON");
    // Do NOT set m_loaded on failure — otherwise menus offer controls for a
    // plugin that never loaded.
    return false;
#endif
}

void Vst3Host::unload(){
    QMutexLocker lock(&m_lock);
    m_active=false;
    m_activeName.clear();
#ifdef EOP_HAVE_VST3_SDK
    if(impl){
        auto *imp=(Impl*)impl;
        // No in-flight process() can be running: it holds m_lock too.
        if(imp->proc){ imp->proc->setProcessing(false); imp->proc->release(); }
        if(imp->comp){ imp->comp->setActive(false); imp->comp->release(); }
        if(imp->ctrl) imp->ctrl->release();
        if(imp->factory) imp->factory->release();
        imp->lib.unload();
        delete imp;
        impl=nullptr;
    }
#endif
    m_loaded.clear();
}

bool Vst3Host::isLoaded() const{ QMutexLocker l(&m_lock); return !m_loaded.isEmpty(); }
QString Vst3Host::loadedName() const{ QMutexLocker l(&m_lock); return m_loaded; }
bool Vst3Host::isActive() const{ QMutexLocker l(&m_lock); return m_active; }
QString Vst3Host::activePluginName() const{ QMutexLocker l(&m_lock); return m_activeName; }

void Vst3Host::setSampleRate(int rate){
    m_sampleRate.store(std::clamp(rate, 8000, 192000), std::memory_order_relaxed);
#ifdef EOP_HAVE_VST3_SDK
    QMutexLocker l(&m_lock);
    if(!impl) return;
    auto *imp=(Impl*)impl;
    if(imp->sampleRate == rate) return;
    if(imp->proc){
        ProcessSetup setup{};
        setup.processMode=kRealtime;
        setup.symbolicSampleSize=kSample32;
        setup.sampleRate=rate;
        setup.maxSamplesPerBlock=256;
        imp->proc->setupProcessing(setup);
    }
    imp->sampleRate = rate;
#else
    (void)rate;
#endif
}

void Vst3Host::setActive(bool on)
{
    QMutexLocker l(&m_lock);
    m_active = on;
#ifdef EOP_HAVE_VST3_SDK
    if(!impl) return;
    auto *imp = (Impl*)impl;
    if(imp->proc) imp->proc->setProcessing(on);
    if(imp->comp) imp->comp->setActive(on);
#endif
}

void Vst3Host::process(float *stereo, int frames, int sampleRate){
    QMutexLocker l(&m_lock);
    if(!m_active) return;
#ifdef EOP_HAVE_VST3_SDK
    (void)sampleRate; // configured via setSampleRate() on the GUI thread
    if(!impl||!stereo||frames<=0) return;
    auto *imp=(Impl*)impl;
    if(!imp->proc || !imp->proc->canProcessSampleSize(kSample32)) return;
    imp->inL.resize(frames); imp->inR.resize(frames); imp->outL.resize(frames); imp->outR.resize(frames);
    for(int i=0;i<frames;i++){ imp->inL[i]=stereo[i*2]; imp->inR[i]=stereo[i*2+1]; }
    imp->inPtrs[0]=imp->inL.data(); imp->inPtrs[1]=imp->inR.data();
    imp->outPtrs[0]=imp->outL.data(); imp->outPtrs[1]=imp->outR.data();
    AudioBusBuffers inBuf; inBuf.numChannels=2; inBuf.channelBuffers32=imp->inPtrs; inBuf.silenceFlags=0;
    AudioBusBuffers outBuf; outBuf.numChannels=2; outBuf.channelBuffers32=imp->outPtrs; outBuf.silenceFlags=0;
    ProcessData data;
    data.processMode=kRealtime;
    data.symbolicSampleSize=kSample32;
    data.numSamples=frames;
    data.numInputs=1; data.numOutputs=1;
    data.inputs=&inBuf; data.outputs=&outBuf;
    data.inputEvents=&imp->inputs;
    if(imp->proc->process(data)==kResultOk){
        for(int i=0;i<frames;i++){ stereo[i*2]=imp->outL[i]; stereo[i*2+1]=imp->outR[i]; }
    }
    imp->inputs.clear();
#endif
}

void Vst3Host::noteOn(int midiNote, int vel){
    QMutexLocker l(&m_lock);
    if(!m_active || !impl) return;
#ifdef EOP_HAVE_VST3_SDK
    auto *imp=(Impl*)impl;
    Event e{};
    e.type = Event::kNoteOnEvent;
    e.flags = Event::kIsLive;
    e.noteOn.channel = 0;
    e.noteOn.pitch = static_cast<int16>(midiNote);
    e.noteOn.velocity = vel/127.f;
    e.noteOn.noteId = -1;
    e.noteOn.tuning = 0.f;
    imp->inputs.addEvent(e);
#else
    (void)midiNote; (void)vel;
#endif
}
void Vst3Host::noteOff(int midiNote){
    QMutexLocker l(&m_lock);
    if(!m_active || !impl) return;
#ifdef EOP_HAVE_VST3_SDK
    auto *imp=(Impl*)impl;
    Event e{};
    e.type = Event::kNoteOffEvent;   // NOT the first field — busIndex is first!
    e.flags = Event::kIsLive;
    e.noteOff.channel = 0;
    e.noteOff.pitch = static_cast<int16>(midiNote);
    e.noteOff.velocity = 0.f;
    e.noteOff.noteId = -1;
    imp->inputs.addEvent(e);
#else
    (void)midiNote;
#endif
}
