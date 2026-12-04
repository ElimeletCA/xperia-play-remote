#ifndef XPERIA_OMX_TRACE_H
#define XPERIA_OMX_TRACE_H

#include <android/log.h>
#include <media/IOMX.h>
#include <OMX_Component.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include "credit_recovery.h"

static int64_t nowUs();

namespace xperia {
using namespace android;

struct Frame {
    int64_t pts, rawPts, received, read, empty, emptyReturn, emptyDone, fillDone, output;
    int64_t renderBegin, rendered, releaseBegin, released, refill;
    uint64_t serial;
    unsigned inFlight, networkDepth, outputDepth, deferredDepth;
};
class Trace : public RefBase {
public:
    Trace(int rate,bool live) : fps(rate), live(live), registered(0), flight(0), maxFlight(0), emptyCount(0),
        inputCallbacks(0), outputCallbacks(0), outputDepth(0), unknownOutput(0), repeatedOutput(0),
        unknownInput(0), ptsAdjustments(0), windowStart(0), lastQueued(0) {
        pthread_mutex_init(&lock, NULL);
        memset(frames, 0, sizeof(frames));
        memset(pending, 0, sizeof(pending));
        memset(outputBuffers, 0, sizeof(outputBuffers));
        memset(&progress, 0, sizeof(progress));
    }
    ~Trace() { pthread_mutex_destroy(&lock); }
    Frame *byPts(int64_t pts) {
        if (live) {
            unsigned low=registered>kCapacity ? registered-kCapacity : 0;
            unsigned high=registered;
            while (low<high) {
                unsigned middle=(low+high)/2;
                if (frames[middle%kCapacity].pts<pts) low=middle+1;
                else high=middle;
            }
            Frame *match=frames+(low%kCapacity);
            return low<registered && match->pts==pts ? match : NULL;
        }
        if (pts < 0 || pts > 31000000) return NULL;
        unsigned i = (unsigned(pts/1000)*fps + 500)/1000;
        return i < 900 ? frames+i : NULL;
    }
    void registerFrame(int64_t pts, int64_t assembled, uint64_t serial, int64_t rawPts, unsigned networkDepth) {
        if (!live) return;
        pthread_mutex_lock(&lock);
        Frame &f=frames[registered++%kCapacity];
        memset(&f,0,sizeof(f));
        f.pts=pts;
        f.rawPts=rawPts;
        f.received=assembled;
        f.serial=serial;
        f.networkDepth=networkDepth;
        if (!windowStart) windowStart=assembled;
        if (rawPts!=pts) ++ptsAdjustments;
        pthread_mutex_unlock(&lock);
    }
    void record(int64_t pts, int64_t Frame::*field, int64_t t) {
        pthread_mutex_lock(&lock);
        if (field==&Frame::output) progress.read=t;
        if (field==&Frame::rendered) progress.rendered=t;
        if (field==&Frame::released) progress.released=t;
        Frame *f = byPts(pts);
        if (f) {
            if (field==&Frame::output && !f->output && f->fillDone && outputDepth) --outputDepth;
            f->*field = t;
        }
        pthread_mutex_unlock(&lock);
    }
    void pushed(IOMX::buffer_id id, int64_t pts, unsigned deferredDepth) {
        pthread_mutex_lock(&lock);
        Frame *f=byPts(pts);
        if (f) { f->empty=nowUs(); f->deferredDepth=deferredDepth; f->inFlight=++flight; if (flight>maxFlight) maxFlight=flight; }
        for (unsigned i=0;i<64;++i) if (pending[i].id==id || !pending[i].id) {
            pending[i].id=id; pending[i].pts=pts; break;
        }
        ++emptyCount;
        pthread_mutex_unlock(&lock);
    }
    void callback(const omx_message& msg) {
        const int64_t t = nowUs();
        pthread_mutex_lock(&lock);
        if (msg.type == omx_message::EMPTY_BUFFER_DONE) {
            ++inputCallbacks;
            progress.ebd=t;
            bool matched=false;
            for (unsigned i=0;i<64;++i) if (pending[i].id == msg.u.buffer_data.buffer) {
                Frame *f=byPts(pending[i].pts);
                if (f) { f->emptyDone=t; matched=true; }
                pending[i].id=NULL;
                break;
            }
            if (!matched) ++unknownInput;
        } else if (msg.type == omx_message::FILL_BUFFER_DONE && msg.u.extended_buffer_data.range_length) {
            ++outputCallbacks;
            progress.fbd=t;
            Frame *f=byPts(msg.u.extended_buffer_data.timestamp);
            if (!f || !f->empty) ++unknownOutput;
            else if (f->fillDone) ++repeatedOutput;
            else {
                f->fillDone=t;
                f->outputDepth=++outputDepth;
                if (flight) --flight;
                IOMX::buffer_id id=msg.u.extended_buffer_data.buffer;
                for (unsigned i=0;i<64;++i) if (outputBuffers[i].id==id || !outputBuffers[i].id) {
                    outputBuffers[i].id=id;
                    outputBuffers[i].pts=f->pts;
                    break;
                }
            }
        }
        pthread_mutex_unlock(&lock);
    }
    PipelineProgress snapshot() {
        pthread_mutex_lock(&lock);
        PipelineProgress result=progress;
        result.ready=outputDepth;
        pthread_mutex_unlock(&lock);
        return result;
    }

    bool hasNewerReadyFrame(int64_t pts, int64_t now, int64_t minimumWait) {
        pthread_mutex_lock(&lock);
        Frame *f=byPts(pts);
        // The current frame is still included because this runs before output dequeue is recorded.
        bool stale=f && f->fillDone && now-f->fillDone>minimumWait && outputDepth>=2;
        pthread_mutex_unlock(&lock);
        return stale;
    }

    void refilling(IOMX::buffer_id id) {
        if (!live) return;
        pthread_mutex_lock(&lock);
        for (unsigned i=0;i<64;++i) if (outputBuffers[i].id==id) {
            Frame *f=byPts(outputBuffers[i].pts);
            if (f && !f->refill) f->refill=progress.refill=nowUs();
            outputBuffers[i].id=NULL;
            break;
        }
        pthread_mutex_unlock(&lock);
    }

    void window(int64_t end, int decoded, int queued) {
        pthread_mutex_lock(&lock);
        if (end<=windowStart) { pthread_mutex_unlock(&lock); return; }
        unsigned peakNetwork=0, peakDeferred=0, peakUnresolved=0, peakOutput=0, matched=0;
        uint64_t firstId=0, lastId=0;
        unsigned begin=registered>kCapacity ? registered-kCapacity : 0;
        for (unsigned i=begin;i<registered;++i) {
            const Frame &f=frames[i%kCapacity];
            if (f.rendered<=windowStart || f.rendered>end) continue;
            if (!firstId) firstId=f.serial;
            lastId=f.serial;
            if (f.empty && f.fillDone) ++matched;
            if (f.networkDepth>peakNetwork) peakNetwork=f.networkDepth;
            if (f.deferredDepth>peakDeferred) peakDeferred=f.deferredDepth;
            if (f.inFlight>peakUnresolved) peakUnresolved=f.inFlight;
            if (f.outputDepth>peakOutput) peakOutput=f.outputDepth;
        }
        __android_log_print(ANDROID_LOG_INFO,"XperiaOMX",
            "m9_window decoded=%d delivered=%d span_us=%lld id_first=%llu id_last=%llu matched=%u "
            "network_max=%u deferred_max=%u submitted_without_fbd_max=%u output_max=%u unmatched_ebd=%u unmatched_fbd=%u duplicate_fbd=%u pts_adjusted=%u",
            decoded,queued-lastQueued,(long long)(end-windowStart),(unsigned long long)firstId,(unsigned long long)lastId,
            matched,peakNetwork,peakDeferred,peakUnresolved,peakOutput,unknownInput,unknownOutput,repeatedOutput,ptsAdjustments);
        reportStage("network_queue_copy", &Frame::received,&Frame::read,end);
        reportStage("source_to_etb", &Frame::read,&Frame::empty,end);
        reportStage("etb_binder", &Frame::empty,&Frame::emptyReturn,end);
        reportStage("etb_to_ebd", &Frame::empty,&Frame::emptyDone,end);
        reportStage("etb_to_fbd", &Frame::empty,&Frame::fillDone,end);
        reportStage("fbd_to_output", &Frame::fillDone,&Frame::output,end);
        reportStage("output_to_render", &Frame::output,&Frame::renderBegin,end);
        reportStage("renderer_including_internal_conversion", &Frame::renderBegin,&Frame::rendered,end);
        reportStage("release_call", &Frame::releaseBegin,&Frame::released,end);
        reportStage("fbd_to_refill", &Frame::fillDone,&Frame::refill,end);
        reportStage("au_to_render", &Frame::received,&Frame::rendered,end);
        windowStart=end;
        lastQueued=queued;
        pthread_mutex_unlock(&lock);
    }

    void report(int count) {
        pthread_mutex_lock(&lock);
        __android_log_print(ANDROID_LOG_INFO,"XperiaOMX","binder_counts empty=%u ebd=%u fbd=%u max_inflight=%u",
                            emptyCount,inputCallbacks,outputCallbacks,maxFlight);
        if (live) {
            pthread_mutex_unlock(&lock);
            return;
        }
        int first=fps/2, end=count-fps;
        for (int i=first;i<end && i<900;++i) {
            const Frame& f=frames[i];
            if (!f.received || !f.read || !f.empty || !f.emptyDone || !f.fillDone || !f.output || !f.released) continue;
            __android_log_print(ANDROID_LOG_INFO,"XperiaOMX",
                "au id=%d rx=%lld read=%lld etb=%lld ebd=%lld fbd=%lld out=%lld render_start=%lld render=%lld release=%lld inflight=%u",
                i, (long long)f.received,(long long)f.read,(long long)f.empty,(long long)f.emptyDone,
                (long long)f.fillDone,(long long)f.output,(long long)f.renderBegin,(long long)f.rendered,(long long)f.released,f.inFlight);
        }
        pthread_mutex_unlock(&lock);
    }
private:
    static const unsigned kCapacity=4096;

    void reportStage(const char* name, int64_t Frame::*start, int64_t Frame::*end, int64_t windowEnd) {
        int64_t values[kCapacity];
        unsigned n=0;
        unsigned begin=registered>kCapacity ? registered-kCapacity : 0;
        for (unsigned i=begin;i<registered;++i) {
            const Frame& f=frames[i%kCapacity];
            if (f.rendered>windowStart && f.rendered<=windowEnd && f.*end<=windowEnd
                    && f.*start && f.*end>=f.*start) values[n++]=f.*end-f.*start;
        }
        if (!n) return;
        qsort(values,n,sizeof(int64_t),compareTime);
        __android_log_print(ANDROID_LOG_INFO,"XperiaOMX",
            "live_stage name=%s samples=%u min_us=%lld median_us=%lld p95_us=%lld max_us=%lld",name,n,
            (long long)values[0],(long long)((values[(n-1)/2]+values[n/2])/2),
            (long long)values[(95*n+99)/100-1],(long long)values[n-1]);
    }

    const int fps;
    const bool live;
    unsigned registered;
    Frame frames[kCapacity];
    struct { IOMX::buffer_id id; int64_t pts; } pending[64];
    struct { IOMX::buffer_id id; int64_t pts; } outputBuffers[64];
    pthread_mutex_t lock;
    unsigned flight,maxFlight,emptyCount,inputCallbacks,outputCallbacks;
    unsigned outputDepth,unknownOutput,repeatedOutput,unknownInput,ptsAdjustments;
    int64_t windowStart;
    int lastQueued;
    PipelineProgress progress;
};

class Observer : public BnOMXObserver {
public:
    Observer(const sp<IOMXObserver>& next,const sp<Trace>& trace): target(next), log(trace) {}
    void onMessage(const omx_message& msg) {
        log->callback(msg);
        target->onMessage(msg);
    }
private:
    sp<IOMXObserver> target;
    sp<Trace> log;
};

class Tap : public BnOMX {
public:
    Tap(const sp<IOMX>& real,const sp<Trace>& trace,bool decodeOrder,bool minimumBuffers,unsigned credits,bool boundedRecovery,void (*finishInput)())
        : target(real), log(trace), ports(0), decodeOrder(decodeOrder), minimumBuffers(minimumBuffers),
          decoder(0), limit(credits), experimentalRecovery(boundedRecovery && credits==4 && finishInput), endInput(finishInput), inFlight(0), used(0), peakPending(0), peakInFlight(0), bypass(false) {
        pthread_mutex_init(&inputLock,NULL);
        watchdogRunning=false;
        watchdogStop=false;
        retiredWithoutOutput=0;
        noProgressSince=0;
        timedFallback=false;
        lastDecision=CreditRecovery::Wait;
        recoveryExpired=false;
        if (limit) {
            watchdogRunning=pthread_create(&watchdog,NULL,watchInput,this)==0;
            if (!watchdogRunning && !experimentalRecovery) bypass=true;
        }
    }
    ~Tap() {
        stopWatchdog();
        pthread_mutex_destroy(&inputLock);
    }
    bool livesLocally(pid_t pid) { return target->livesLocally(pid); }
    status_t listNodes(List<ComponentInfo>* list) { return target->listNodes(list); }
    status_t allocateNode(const char* name,const sp<IOMXObserver>& observer,node_id* node) {
        status_t result=target->allocateNode(name,new Observer(observer,log),node);
        if (result==OK) decoder=*node;
        if (result != OK || !decodeOrder || strcmp(name,"OMX.qcom.video.decoder.avc")) return result;
        // Qualcomm QOMX_VIDEO_DECODER_PICTURE_ORDER, verified against this firmware.
        struct {
            OMX_U32 size;
            OMX_VERSIONTYPE version;
            OMX_U32 port;
            OMX_U32 pictureOrder;
        } order={};
        order.size=sizeof(order);
        order.version.s.nVersionMajor=1;
        order.version.s.nVersionMinor=1;
        order.port=1;
        order.pictureOrder=2;
        result=target->setParameter(*node,static_cast<OMX_INDEXTYPE>(0x7f000010),&order,sizeof(order));
        __android_log_print(ANDROID_LOG_INFO,"XperiaOMX","qcom_decode_order status=%d",result);
        if (result != OK) target->freeNode(*node);
        return result;
    }
    status_t freeNode(node_id node) { decoder=0; return target->freeNode(node); }
    status_t outputLayout(OMX_PARAM_PORTDEFINITIONTYPE* layout) {
        memset(layout,0,sizeof(*layout));
        layout->nSize=sizeof(*layout);
        layout->nVersion.s.nVersionMajor=1;
        layout->nVersion.s.nVersionMinor=1;
        layout->nPortIndex=1;
        return target->getParameter(decoder,OMX_IndexParamPortDefinition,layout,sizeof(*layout));
    }
    void reportCrop() {
        OMX_CONFIG_RECTTYPE crop={};
        crop.nSize=sizeof(crop);
        crop.nVersion.s.nVersionMajor=1;
        crop.nVersion.s.nVersionMinor=1;
        crop.nPortIndex=1;
        status_t result=target->getConfig(decoder,OMX_IndexConfigCommonOutputCrop,&crop,sizeof(crop));
        __android_log_print(ANDROID_LOG_INFO,"XperiaOMX",
            "output_crop status=%d left=%ld top=%ld width=%lu height=%lu",result,crop.nLeft,crop.nTop,crop.nWidth,crop.nHeight);
    }
    status_t sendCommand(node_id n, OMX_COMMANDTYPE c, OMX_S32 p) {
        if (limit && ((c==OMX_CommandFlush && (p==0 || p==-1)) ||
                (c==OMX_CommandStateSet && p==OMX_StateIdle))) {
            pthread_mutex_lock(&inputLock);
            if (used) {
                bypass=true;
                drainInput();
            }
            pthread_mutex_unlock(&inputLock);
        }
        return target->sendCommand(n,c,p);
    }
    status_t getParameter(node_id n, OMX_INDEXTYPE i, void* p,size_t s) {
        status_t result=target->getParameter(n,i,p,s);
        if (result==OK && minimumBuffers && i==OMX_IndexParamPortDefinition && s==sizeof(OMX_PARAM_PORTDEFINITIONTYPE)) {
            OMX_PARAM_PORTDEFINITIONTYPE* port=static_cast<OMX_PARAM_PORTDEFINITIONTYPE*>(p);
            if (port->nPortIndex==1 && port->nBufferCountMin>0 && port->nBufferCountActual>port->nBufferCountMin) {
                OMX_PARAM_PORTDEFINITIONTYPE limited=*port;
                limited.nBufferCountActual=limited.nBufferCountMin;
                status_t adjusted=target->setParameter(n,i,&limited,s);
                __android_log_print(ANDROID_LOG_INFO,"XperiaOMX",
                    "min_port_buffers port=%lu old=%lu requested=%lu status=%d",
                    port->nPortIndex,port->nBufferCountActual,limited.nBufferCountActual,adjusted);
                if (adjusted==OK) result=target->getParameter(n,i,p,s);
            }
        }
        if (result==OK && i==OMX_IndexParamPortDefinition && s==sizeof(OMX_PARAM_PORTDEFINITIONTYPE) && ports<12) {
            const OMX_PARAM_PORTDEFINITIONTYPE* d=static_cast<OMX_PARAM_PORTDEFINITIONTYPE*>(p);
            ++ports;
            __android_log_print(ANDROID_LOG_INFO,"XperiaOMX",
                "port index=%lu min=%lu actual=%lu bytes=%lu",d->nPortIndex,d->nBufferCountMin,d->nBufferCountActual,d->nBufferSize);
            if (d->nPortIndex==1 && d->eDomain==OMX_PortDomainVideo) {
                const OMX_VIDEO_PORTDEFINITIONTYPE& v=d->format.video;
                __android_log_print(ANDROID_LOG_INFO,"XperiaOMX",
                    "port_layout width=%lu height=%lu stride=%ld slice_height=%lu color=0x%x",
                    v.nFrameWidth,v.nFrameHeight,v.nStride,v.nSliceHeight,v.eColorFormat);
            }
        }
        return result;
    }
    status_t setParameter(node_id n, OMX_INDEXTYPE i, const void* p,size_t s) { return target->setParameter(n,i,p,s); }
    status_t getConfig(node_id n, OMX_INDEXTYPE i, void* p,size_t s) { return target->getConfig(n,i,p,s); }
    status_t setConfig(node_id n, OMX_INDEXTYPE i, const void* p,size_t s) { return target->setConfig(n,i,p,s); }
    status_t useBuffer(node_id n, OMX_U32 p,const sp<IMemory>& m,buffer_id* b) { return target->useBuffer(n,p,m,b); }
    status_t allocateBuffer(node_id n,OMX_U32 p,size_t s,buffer_id* b,void** d) { return target->allocateBuffer(n,p,s,b,d); }
    status_t allocateBufferWithBackup(node_id n,OMX_U32 p,const sp<IMemory>& m,buffer_id* b) {
        return target->allocateBufferWithBackup(n,p,m,b);
    }
    status_t freeBuffer(node_id n,OMX_U32 p,buffer_id b) { return target->freeBuffer(n,p,b); }
    status_t fillBuffer(node_id n,buffer_id b) { log->refilling(b); return target->fillBuffer(n,b); }
    status_t emptyBuffer(node_id n,buffer_id b,OMX_U32 o,OMX_U32 s,OMX_U32 f,OMX_TICKS t) {
        Input input={n,b,o,s,f,t};
        if (!limit) return sendInput(input);
        pthread_mutex_lock(&inputLock);
        status_t result=OK;
        if (!used && (bypass || !isPicture(input) || inFlight<limit)) result=sendInput(input);
        else if (used<kMaxDeferred) {
            if (!used) noProgressSince=nowUs();
            deferred[used++]=input;
            if (used>peakPending) peakPending=used;
        } else result=NO_MEMORY;
        pthread_mutex_unlock(&inputLock);
        return result;
    }
    void outputConsumed(int64_t pts) {
        if (!limit) return;
        pthread_mutex_lock(&inputLock);
        noProgressSince=nowUs();
        unsigned consumed=0;
        while (consumed<inFlight && outstanding[consumed]<=pts) ++consumed;
        if (consumed) {
            retiredWithoutOutput+=consumed-(outstanding[consumed-1]==pts ? 1 : 0);
            inFlight-=consumed;
            memmove(outstanding,outstanding+consumed,inFlight*sizeof(*outstanding));
        }
        drainInput();
        pthread_mutex_unlock(&inputLock);
    }
    void stopWatchdog() {
        if (!watchdogRunning) return;
        pthread_mutex_lock(&inputLock);
        watchdogStop=true;
        bypass=true;
        drainInput();
        pthread_mutex_unlock(&inputLock);
        pthread_join(watchdog,NULL);
        watchdogRunning=false;
    }
    bool expired() {
        if (!experimentalRecovery) return false;
        pthread_mutex_lock(&inputLock);
        bool expired=recoveryExpired;
        pthread_mutex_unlock(&inputLock);
        return expired;
    }
    void reportCredits() {
        pthread_mutex_lock(&inputLock);
        if (limit) __android_log_print(ANDROID_LOG_INFO,"XperiaOMX",
            "input_credits limit=%u peak_inflight=%u peak_deferred=%u retired_without_output=%u timed_fallback=%d",
            limit,peakInFlight,peakPending,retiredWithoutOutput,timedFallback);
        pthread_mutex_unlock(&inputLock);
    }
    status_t getExtensionIndex(node_id n,const char* name,OMX_INDEXTYPE* i) { return target->getExtensionIndex(n,name,i); }
    sp<IOMXRenderer> createRenderer(const sp<ISurface>& s,const char* c,OMX_COLOR_FORMATTYPE f,
        size_t w,size_t h,size_t dw,size_t dh,int32_t r) { return target->createRenderer(s,c,f,w,h,dw,dh,r); }
private:
    struct Input {
        node_id node;
        buffer_id buffer;
        OMX_U32 offset,size,flags;
        OMX_TICKS pts;
    };
    static const unsigned kMaxDeferred=16;

    static bool isPicture(const Input& input) {
        return input.size && !(input.flags & OMX_BUFFERFLAG_CODECCONFIG);
    }
    status_t sendInput(const Input& input) {
        if (isPicture(input)) {
            if (limit && !bypass) {
                if (experimentalRecovery && !inFlight) noProgressSince=nowUs();
                outstanding[inFlight++]=input.pts;
                if (inFlight>peakInFlight) peakInFlight=inFlight;
            }
            log->pushed(input.buffer,input.pts,limit ? used : 0);
        }
        status_t status=target->emptyBuffer(input.node,input.buffer,input.offset,input.size,input.flags,input.pts);
        if (isPicture(input) && status==OK) log->record(input.pts,&Frame::emptyReturn,nowUs());
        return status;
    }
    void drainInput() {
        while (used && (bypass || !isPicture(deferred[0]) || inFlight<limit)) {
            status_t status=sendInput(deferred[0]);
            --used;
            memmove(deferred,deferred+1,used*sizeof(Input));
            if (status!=OK) __android_log_print(ANDROID_LOG_WARN,"XperiaOMX","deferred_etb status=%d",status);
        }
    }
    static void* watchInput(void* cookie) {
        Tap* self=static_cast<Tap*>(cookie);
        for (;;) {
            usleep(50000);
            pthread_mutex_lock(&self->inputLock);
            if (self->watchdogStop) {
                pthread_mutex_unlock(&self->inputLock);
                return NULL;
            }
            const bool waiting=self->used ||
                (self->experimentalRecovery && self->inFlight>=self->limit);
            if (!self->bypass && waiting && nowUs()-self->noProgressSince>450000) {
                if (self->experimentalRecovery) {
                    bool expired=self->recoverInput();
                    pthread_mutex_unlock(&self->inputLock);
                    if (expired) {
                        self->endInput();
                        return NULL;
                    }
                    continue;
                }
                self->bypass=true;
                self->timedFallback=true;
                __android_log_print(ANDROID_LOG_WARN,"XperiaOMX","input_credit_timeout limit=%u",self->limit);
                self->drainInput();
            }
            pthread_mutex_unlock(&self->inputLock);
        }
    }
    bool recoverInput() {
        const int64_t now=nowUs();
        const PipelineProgress progress=log->snapshot();
        const CreditRecovery::Decision decision=recovery.poll(now,noProgressSince,progress,inFlight,used!=0);
        if (decision==CreditRecovery::Wait) return false;
        if (decision!=lastDecision || decision==CreditRecovery::GrantOne) {
            __android_log_print(ANDROID_LOG_INFO,"XperiaOMX",
                "bounded_recovery us=%lld deferred_age=%lld decision=%d in_flight=%u ready=%u ebd_age=%lld fbd_age=%lld read_age=%lld render_age=%lld release_age=%lld refill_age=%lld",
                (long long)now,(long long)(now-noProgressSince),decision,inFlight,progress.ready,(long long)(now-progress.ebd),(long long)(now-progress.fbd),
                (long long)(now-progress.read),(long long)(now-progress.rendered),
                (long long)(now-progress.released),(long long)(now-progress.refill));
        }
        lastDecision=decision;
        if (decision==CreditRecovery::Exhausted) {
            recoveryExpired=true;
            return true;
        }
        if (decision!=CreditRecovery::GrantOne) return false;
        status_t status=sendInput(deferred[0]);
        --used;
        memmove(deferred,deferred+1,used*sizeof(Input));
        __android_log_print(ANDROID_LOG_INFO,"XperiaOMX",
            "bounded_etb us=%lld status=%d in_flight=%u peak=%u",(long long)nowUs(),status,inFlight,peakInFlight);
        return false;
    }

    sp<IOMX> target;
    sp<Trace> log;
    unsigned ports;
    const bool decodeOrder;
    const bool minimumBuffers;
    node_id decoder;
    const unsigned limit;
    const bool experimentalRecovery;
    void (*const endInput)();
    bool recoveryExpired;
    CreditRecovery recovery;
    CreditRecovery::Decision lastDecision;
    unsigned inFlight,used,peakPending,peakInFlight;
    bool bypass;
    pthread_mutex_t inputLock;
    Input deferred[kMaxDeferred];
    OMX_TICKS outstanding[kMaxDeferred];
    pthread_t watchdog;
    bool watchdogRunning,watchdogStop,timedFallback;
    unsigned retiredWithoutOutput;
    int64_t noProgressSince;
};
}
#endif
