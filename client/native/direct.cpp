#include <jni.h>
#include <stdio.h>
#include <dlfcn.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <arpa/inet.h>
#include <android/log.h>
#include <binder/IPCThreadState.h>
#include <media/stagefright/MediaBuffer.h>
#include <media/stagefright/MediaSource.h>
#include <media/stagefright/MetaData.h>
#include <media/stagefright/OMXClient.h>
#include <media/stagefright/OMXCodec.h>
#include <surfaceflinger/Surface.h>
#include <pthread.h>

using namespace android;
namespace android {
sp<ANativeWindow> android_Surface_getNativeWindow(JNIEnv*, jobject);
}
#define RECORD(...) __android_log_print(ANDROID_LOG_INFO, "XperiaOMX", __VA_ARGS__)

static int64_t nowUs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return int64_t(ts.tv_sec)*1000000 + ts.tv_nsec/1000;
}

static int compareTime(const void* lhs, const void* rhs) {
    const int64_t a=*static_cast<const int64_t*>(lhs), b=*static_cast<const int64_t*>(rhs);
    return (a>b)-(a<b);
}

static void reportLatency(int64_t* samples,unsigned count,const char* label,int frames) {
    if (!count) return;
    qsort(samples,count,sizeof(*samples),compareTime);
    double sum=0;
    for (unsigned i=0;i<count;++i) sum+=static_cast<int>(samples[i]);
    RECORD("%s origin=assembled_au target=render_return through_frame=%d samples=%u min_us=%lld median_us=%lld p95_us=%lld max_us=%lld mean_us=%lld",
        label,frames,count,(long long)samples[0],(long long)((samples[(count-1)/2]+samples[count/2])/2),
        (long long)samples[(95*count+99)/100-1],(long long)samples[count-1],(long long)static_cast<int>(sum/count));
}

#include "omx_trace.h"

// This diagnostic endpoint serves HTTP/1.0 Annex B with AUDs and no chunking.
static FILE* openStream(const char* source) {
    if (strncmp(source, "http://", 7)) return fopen(source, "rb");
    char host[16], path[96], line[256];
    unsigned port;
    if (sscanf(source, "http://%15[0-9.]:%u/%95[a-zA-Z0-9./_-]", host, &port, path) != 3
            || port == 0 || port > 65535) return NULL;
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return NULL;
    struct timeval timeout = {3, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
    int receiveSize = 16384;
    setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &receiveSize, sizeof(receiveSize));
    sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (inet_pton(AF_INET, host, &addr.sin_addr) != 1 ||
            connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        close(fd);
        return NULL;
    }
    FILE* stream = fdopen(fd, "r+");
    if (!stream) { close(fd); return NULL; }
    if (fprintf(stream, "GET /%s HTTP/1.0\r\nHost: %s\r\nConnection: close\r\n\r\n", path, host) < 0
            || fflush(stream) != 0 || !fgets(line, sizeof(line), stream)
            || strncmp(line + 8, " 200 ", 5)) { fclose(stream); return NULL; }
    while (fgets(line, sizeof(line), stream)) {
        if (!strcmp(line, "\r\n")) return stream;
        if (!strncasecmp(line, "Transfer-Encoding:", 18)) break;
    }
    fclose(stream);
    return NULL;
}

typedef int (*ReceiveUnit)(void*,unsigned,uint64_t*,uint64_t*,uint64_t*,unsigned*);
typedef void (*FinishInput)();

class AnnexBSource : public MediaSource, public MediaBufferObserver {
public:
    AnnexBSource(FILE* file, int width, int height, int fps, int maxFrames, const sp<xperia::Trace>& trace,
                 ReceiveUnit receive, FinishInput finish, FILE* capture, bool paced)
        : received(0), submitted(0), inputReturned(0), mFile(file), mFormat(new MetaData),
          mSize(0), mHaveNextAud(false), mEof(false), mActive(false), mFps(fps), mMax(maxFrames), mTrace(trace),
          mReceive(receive), mFinish(finish), mSourcePts(0), mAssembledAt(0), mSerial(0), mQueue(0), mPreviousPts(-1), mReceiveFailed(false),
          mCapture(capture), mPaced(paced), mStartUs(0) {
        pthread_mutex_init(&mTimestamps, NULL);
        memset(mPts, 0, sizeof(mPts));
        memset(mAt, 0, sizeof(mAt));
        mFormat->setCString(kKeyMIMEType, "video/avc");
        mFormat->setInt32(kKeyWidth, width);
        mFormat->setInt32(kKeyHeight, height);
    }
    ~AnnexBSource() {
        if (mCapture) fclose(mCapture);
        pthread_mutex_destroy(&mTimestamps);
    }
    bool prepare() {
        if (!readUnit()) return false;
        const uint8_t *sps = NULL, *pps = NULL;
        size_t sn = 0, pn = 0;
        for (size_t i = 0; i + 4 < mSize; ++i) {
            if (mUnit[i] || mUnit[i+1] || mUnit[i+2] != 1) continue;
            size_t first = i + 3, end = first + 1;
            while (end + 3 < mSize &&
                (mUnit[end] || mUnit[end+1] || (mUnit[end+2] != 1 &&
                 (mUnit[end+2] || mUnit[end+3] != 1)))) ++end;
            if (end + 3 >= mSize) end = mSize;
            if ((mUnit[first] & 31) == 7) { sps = mUnit + first; sn = end - first; }
            if ((mUnit[first] & 31) == 8) { pps = mUnit + first; pn = end - first; }
        }
        if (!sps || !pps || sn < 4 || sn + pn > 1024) return false;
        uint8_t avcc[1035] = {1, sps[1], sps[2], sps[3], 255, 225,
                             uint8_t(sn >> 8), uint8_t(sn)};
        memcpy(avcc + 8, sps, sn);
        size_t pos = 8 + sn;
        avcc[pos++] = 1;
        avcc[pos++] = pn >> 8;
        avcc[pos++] = pn;
        memcpy(avcc + pos, pps, pn);
        mFormat->setData(kKeyAVCC, kTypeAVCC, avcc, pos + pn);
        return true;
    }
    status_t start(MetaData* = NULL) { mStartUs=nowUs(); mActive = true; return OK; }
    status_t stop() { mActive = false; return OK; }
    sp<MetaData> getFormat() { return mFormat; }
    status_t read(MediaBuffer** out, const ReadOptions* = NULL) {
        *out = NULL;
        if (!mActive || (mMax > 0 && submitted >= mMax)) return ERROR_END_OF_STREAM;
        if (!mSize && !readUnit()) return (mReceiveFailed || (mFile && ferror(mFile))) ? ERROR_IO : ERROR_END_OF_STREAM;
        const unsigned period3=mFps==30 ? 100000u : 50000u;
        const unsigned index=static_cast<unsigned>(submitted);
        const int64_t indexPts=(index/3)*period3+(index%3)*period3/3;
        if (mPaced) {
            int64_t delay=mStartUs+indexPts-nowUs();
            if (delay>0) usleep(static_cast<useconds_t>(delay));
        }
        const int64_t ready = nowUs();
        if (mCapture) {
            static const uint8_t aud[]={0,0,0,1,9,0xf0};
            if (fwrite(aud,1,sizeof(aud),mCapture)!=sizeof(aud) || fwrite(mUnit,1,mSize,mCapture)!=mSize) {
                RECORD("capture write error");
                fclose(mCapture);
                mCapture=NULL;
            }
        }
        MediaBuffer* buffer = new MediaBuffer(mSize);
        memcpy(buffer->data(), mUnit, mSize);
        buffer->set_range(0, mSize);
        int64_t pts = mReceive ? mSourcePts : indexPts;
        if (mReceive) {
            if (pts<=mPreviousPts) pts=mPreviousPts+1;
            mPreviousPts=pts;
            mTrace->registerFrame(pts,mAssembledAt,mSerial,mSourcePts,mQueue);
        } else mTrace->record(pts, &xperia::Frame::received, ready);
        mTrace->record(pts, &xperia::Frame::read, nowUs());
        const unsigned slot = submitted & 127;
        {
            pthread_mutex_lock(&mTimestamps);
            mPts[slot] = pts;
            mAt[slot] = mReceive ? mAssembledAt : nowUs();
            pthread_mutex_unlock(&mTimestamps);
        }
        buffer->meta_data()->setInt64(kKeyTime, pts);
        mSize = 0;
        if (__sync_add_and_fetch(&submitted, 1)==mMax && mFinish) mFinish();
        buffer->setObserver(this);
        buffer->add_ref();
        *out = buffer;
        return OK;
    }
    void signalBufferReturned(MediaBuffer* buffer) {
        __sync_add_and_fetch(&inputReturned, 1);
        buffer->setObserver(NULL);
        buffer->release();
    }
    int64_t submittedAt(int64_t pts) {
        pthread_mutex_lock(&mTimestamps);
        int64_t found = 0;
        for (unsigned i = 0; i < 128; ++i) {
            if (mAt[i] && mPts[i] == pts) { found = mAt[i]; break; }
        }
        pthread_mutex_unlock(&mTimestamps);
        return found;
    }
    volatile int received, submitted, inputReturned;
private:
    bool readUnit() {
        if (mReceive) {
            int n=mReceive(mUnit,sizeof(mUnit),&mSourcePts,&mAssembledAt,&mSerial,&mQueue);
            if (n<=0) { mReceiveFailed=n<0; return false; }
            mSize=n;
            __sync_add_and_fetch(&received,1);
            return true;
        }
        if (mEof && !mHaveNextAud) return false;
        uint32_t history = 0xffffffff;
        if (mHaveNextAud) {
            mUnit[0]=0; mUnit[1]=0; mUnit[2]=1; mUnit[3]=mAud;
            mSize=4; history=0x00000100 | mAud;
        }
        bool firstAud = mHaveNextAud;
        mHaveNextAud = false;
        int c;
        while ((c = getc(mFile)) != EOF) {
            if (mSize >= sizeof(mUnit)) { mEof = true; mSize = 0; return false; }
            mUnit[mSize++] = c;
            history = (history << 8) | uint32_t(c);
            if ((history >> 8) == 1 && (c & 31) == 9) {
                if (firstAud) {
                    mHaveNextAud = true;
                    mAud = c;
                    mSize -= 4;
                    break;
                }
                firstAud = true;
            }
        }
        if (c == EOF) mEof = true;
        if (mSize) __sync_add_and_fetch(&received, 1);
        return mSize != 0;
    }
    FILE* mFile;
    sp<MetaData> mFormat;
    uint8_t mUnit[524288];
    size_t mSize;
    bool mHaveNextAud, mEof, mActive;
    uint8_t mAud;
    int mFps, mMax;
    sp<xperia::Trace> mTrace;
    ReceiveUnit mReceive;
    FinishInput mFinish;
    uint64_t mSourcePts, mAssembledAt, mSerial;
    unsigned mQueue;
    int64_t mPreviousPts;
    bool mReceiveFailed;
    FILE* mCapture;
    bool mPaced;
    int64_t mStartUs;
    pthread_mutex_t mTimestamps;
    int64_t mPts[128], mAt[128];
};

// A queued buffer is owned by this worker until render finishes or a newer
// decoded frame replaces it. At most one buffer waits behind an active render.
class LatestRenderer {
public:
    LatestRenderer(const sp<xperia::Trace>& t,bool retainAll)
        : trace(t), pending(NULL), closing(false), running(false), delivered(0),
          replaced(0), total(0), retainAll(retainAll) {
        pthread_mutex_init(&lock,NULL);
        pthread_cond_init(&changed,NULL);
    }
    ~LatestRenderer() { finish(); pthread_cond_destroy(&changed); pthread_mutex_destroy(&lock); }
    bool start() { running = pthread_create(&thread,NULL,run,this)==0; return running; }
    void offer(MediaBuffer* buffer,const sp<IOMXRenderer>& render,void* id,int64_t pts) {
        pthread_mutex_lock(&lock);
        while (retainAll && pending) pthread_cond_wait(&changed,&lock);
        MediaBuffer* old=pending;
        const int64_t oldPts=stamp;
        pending=buffer; renderer=render; handle=id; stamp=pts;
        if (old) ++replaced;
        pthread_cond_signal(&changed);
        pthread_mutex_unlock(&lock);
        if (old) { old->release(); trace->record(oldPts,&xperia::Frame::released,nowUs()); }
    }
    void finish() {
        if (!running) return;
        pthread_mutex_lock(&lock); closing=true; pthread_cond_signal(&changed); pthread_mutex_unlock(&lock);
        pthread_join(thread,NULL);
        running=false;
    }
    int delivered, replaced;
    int64_t total;
private:
    static void* run(void* arg) { static_cast<LatestRenderer*>(arg)->work(); return NULL; }
    void work() {
        for (;;) {
            pthread_mutex_lock(&lock);
            while (!pending && !closing) pthread_cond_wait(&changed,&lock);
            if (!pending) { pthread_mutex_unlock(&lock); return; }
            MediaBuffer* buffer=pending; pending=NULL;
            sp<IOMXRenderer> r=renderer; renderer.clear();
            void* h=handle; int64_t pts=stamp;
            pthread_cond_signal(&changed);
            pthread_mutex_unlock(&lock);
            int64_t begin=nowUs();
            trace->record(pts,&xperia::Frame::renderBegin,begin);
            r->render((IOMX::buffer_id)h);
            int64_t end=nowUs();
            ++delivered; total+=end-begin;
            trace->record(pts,&xperia::Frame::rendered,end);
            buffer->release();
            trace->record(pts,&xperia::Frame::released,nowUs());
        }
    }
    sp<xperia::Trace> trace;
    MediaBuffer* pending;
    bool closing,running;
    sp<IOMXRenderer> renderer;
    void* handle;
    int64_t stamp;
    pthread_mutex_t lock;
    pthread_cond_t changed;
    pthread_t thread;
    const bool retainAll;
};

extern "C" JNIEXPORT jint JNICALL
Java_org_xperialegacy_remote_RemoteActivity_directOmx(JNIEnv* env, jobject activity,
        jobject surfaceObject, jstring uri, jint width, jint height, jint fps, jint frames, jint renderMode,
        jboolean decodeOrder, jstring capturePath, jboolean paced, jboolean minimumBuffers,jint credits,jboolean skipStaleOutput, jboolean boundedRecovery) {
    if (width <= 0 || height <= 0 || (fps != 30 && fps != 60) || frames < 0 ||
        (frames > 1800 && frames != 9000 && frames != 27000 && frames != 54000))
        return BAD_VALUE;
    const char* path = env->GetStringUTFChars(uri, NULL);
    const bool moon = !strcmp(path,"sunshine://session");
    if (!moon && (frames==0 || frames>1800)) {
        env->ReleaseStringUTFChars(uri,path);
        return BAD_VALUE;
    }
    void* moonLib=moon ? dlopen("libxperiamoonlight.so",0) : NULL;
    ReceiveUnit receive=moonLib ? (ReceiveUnit)dlsym(moonLib,"xperiaReceiveUnit") : NULL;
    FinishInput finish=moonLib ? (FinishInput)dlsym(moonLib,"xperiaFinishInput") : NULL;
    FinishInput abortInput=moonLib && boundedRecovery ? (FinishInput)dlsym(moonLib,"xperiaAbortInput") : NULL;
    FILE* file = moon ? NULL : openStream(path);
    env->ReleaseStringUTFChars(uri, path);
    if (!file && !receive) { if (moonLib) dlclose(moonLib); RECORD("open failed errno=%d", errno); return ERROR_IO; }
    const int64_t begin = nowUs();
    FILE* capture=NULL;
    if (capturePath) {
        const char* name=env->GetStringUTFChars(capturePath,NULL);
        if (name) {
            capture=fopen(name,"wb");
            env->ReleaseStringUTFChars(capturePath,name);
        }
        if (!capture) RECORD("capture open error errno=%d",errno);
    }
    sp<xperia::Trace> trace = new xperia::Trace(fps,receive!=NULL);
    sp<AnnexBSource> source = new AnnexBSource(file,width,height,fps,frames,trace,receive,finish,capture,paced);
    if (!source->prepare()) { if (file) fclose(file); if (moonLib) dlclose(moonLib); RECORD("missing SPS/PPS or AUD"); return ERROR_MALFORMED; }
    OMXClient client;
    status_t result = client.connect();
    if (result != OK) { if (file) fclose(file); if (moonLib) dlclose(moonLib); return result; }
    sp<xperia::Tap> tap = new xperia::Tap(client.interface(),trace,decodeOrder,minimumBuffers,
                                        decodeOrder && renderMode==0 && credits>=4 && credits<=12 ? credits : 0,boundedRecovery,abortInput);
    sp<MediaSource> codec = OMXCodec::Create(tap, source->getFormat(),
            false, source, "OMX.qcom.video.decoder.avc", 0);
    if (codec == NULL) { client.disconnect(); if (file) fclose(file); if (moonLib) dlclose(moonLib); RECORD("create failed"); return NO_INIT; }
    result = codec->start();
    RECORD("start status=%d render_mode=%d init_us=%lld", result, renderMode, (long long)(nowUs()-begin));
    sp<ANativeWindow> window = android_Surface_getNativeWindow(env, surfaceObject);
    sp<ISurface> surface;
    if (window != NULL) surface = static_cast<Surface*>(window.get())->getISurface();
    sp<IOMXRenderer> renderer;
    int decoded=0, queued=0, returned=0, skipped=0, renderFailures=0, measured=0;
    int64_t total=0, worst=0, renderTotal=0, lastPts=-1, firstOutput=0;
    int64_t liveLatencies[1800], firstDelivery=0, lastDelivery=0;
    unsigned liveSamples=0, staleDrops=0, consecutiveStaleDrops=0;
    int64_t nextStageUs=3000000;
    int nextReport=receive ? 3*fps : fps;
    LatestRenderer worker(trace,renderMode==3);
    const bool asyncRender=(renderMode==2 || renderMode==3) && worker.start();
    jmethodID progressMethod=NULL;
    if (boundedRecovery) {
        jclass cls=env->GetObjectClass(activity);
        progressMethod=env->GetMethodID(cls,"reportFrameReleased","()V");
        env->DeleteLocalRef(cls);
    }
    while (result == OK && (frames==0 || decoded < frames) && !tap->expired()) {
        MediaBuffer* buffer = NULL;
        result = codec->read(&buffer);
        if (result == INFO_FORMAT_CHANGED || (result == OK && renderer == NULL && !renderFailures && renderMode != 1)) {
            sp<MetaData> fmt = codec->getFormat();
            int32_t w=0, h=0, color=0;
            fmt->findInt32(kKeyWidth, &w);
            fmt->findInt32(kKeyHeight, &h);
            fmt->findInt32(kKeyColorFormat, &color);
            RECORD("format width=%d height=%d color=0x%x target=%dx%d",w,h,color,width,height);
            if (receive) tap->reportCrop();
            renderer.clear();
            IPCThreadState::self()->flushCommands();
            if (renderMode != 1 && surface != NULL && w > 0 && h > 0) {
                // The legacy renderer takes the encoded buffer geometry separately from the visible crop.
                int32_t encodedWidth=w, encodedHeight=h;
                OMX_PARAM_PORTDEFINITIONTYPE layout;
                if (color==OMX_COLOR_FormatYUV420SemiPlanar && tap->outputLayout(&layout)==OK &&
                        layout.eDomain==OMX_PortDomainVideo) {
                    const OMX_VIDEO_PORTDEFINITIONTYPE& v=layout.format.video;
                    if (v.nFrameWidth==static_cast<OMX_U32>(w) && v.nFrameHeight==static_cast<OMX_U32>(h) &&
                            v.nStride>=w && v.nSliceHeight>=static_cast<OMX_U32>(h)) {
                        encodedWidth=v.nStride;
                        encodedHeight=v.nSliceHeight;
                    }
                }
                RECORD("renderer_geometry coded=%dx%d visible=%dx%d",encodedWidth,encodedHeight,width,height);
                renderer = client.interface()->createRenderer(surface, "OMX.qcom.video.decoder.avc",
                    (OMX_COLOR_FORMATTYPE)color,encodedWidth,encodedHeight,width,height,0);
            }
            if (renderer == NULL && renderMode != 1) ++renderFailures;
            if (result == INFO_FORMAT_CHANGED) { result = OK; continue; }
        }
        if (result != OK || !buffer) break;
        const bool picture=buffer->range_length()!=0;
        int64_t pts=-1;
        if (picture) {
            ++decoded;
            const int64_t instant=nowUs();
            if (!firstOutput) firstOutput=instant;
            buffer->meta_data()->findInt64(kKeyTime, &pts);
            // The output is already decoded. Skipping presentation does not remove an H.264 reference.
            bool skipPresentation=skipStaleOutput && receive && renderMode==0 && renderer!=NULL &&
                pts>=0 && consecutiveStaleDrops<2 && trace->hasNewerReadyFrame(pts,instant,100000);
            if (skipPresentation) {
                ++staleDrops;
                ++consecutiveStaleDrops;
            } else consecutiveStaleDrops=0;
            if (pts >= 0) { lastPts=pts; trace->record(pts, &xperia::Frame::output, instant); }
            int64_t at = pts < 0 ? 0 : source->submittedAt(pts);
            if (at && instant >= at) {
                int64_t elapsed = instant-at;
                ++measured; total+=elapsed;
                if (elapsed>worst) worst=elapsed;
            }
            void* id = NULL;
            if (!skipPresentation && renderer != NULL && buffer->meta_data()->findPointer(kKeyBufferID, &id)) {
                if (asyncRender) {
                    worker.offer(buffer,renderer,id,pts);
                    ++returned;
                    continue;
                }
                int64_t renderStart=nowUs();
                trace->record(pts,&xperia::Frame::renderBegin,renderStart);
                renderer->render((IOMX::buffer_id)id);
                lastDelivery=nowUs();
                if (!firstDelivery) {
                    firstDelivery=lastDelivery;
                    if (boundedRecovery) RECORD("first_renderer_return us=%lld",(long long)lastDelivery);
                }
                renderTotal+=lastDelivery-renderStart;
                trace->record(pts, &xperia::Frame::rendered, lastDelivery);
                if (receive && at && lastDelivery>=at && decoded>30 && (frames==0 || decoded<=frames-30)) {
                    liveLatencies[liveSamples++]=lastDelivery-at;
                    if ((frames==0 || frames>1800) && liveSamples==900) {
                        reportLatency(liveLatencies,liveSamples,"live_latency_window",decoded);
                        liveSamples=0;
                    }
                }
                ++queued;
            } else ++skipped;
        }
        if (picture && pts>=0) trace->record(pts, &xperia::Frame::releaseBegin, nowUs());
        buffer->release();
        if (picture && pts>=0) {
            trace->record(pts, &xperia::Frame::released, nowUs());
            tap->outputConsumed(pts);
            if (progressMethod) env->CallVoidMethod(activity,progressMethod);
            if (receive && !asyncRender && firstDelivery && lastDelivery-firstDelivery>=nextStageUs) {
                trace->window(lastDelivery, decoded, queued);
                tap->reportCredits();
                if (skipStaleOutput) RECORD("experimental_output cumulative_dropped=%u",staleDrops);
                nextStageUs=nextStageUs==3000000 ? 30000000 : nextStageUs+30000000;
            }
        }
        ++returned;
        if (decoded && (decoded==nextReport || decoded==frames)) {
            RECORD("sample rx=%d in=%d decoded=%d queued=%d pts_us=%lld",
                source->received,source->submitted,decoded,queued,(long long)lastPts);
            nextReport=receive ? nextReport+3*fps : (decoded<3*fps ? nextReport+fps : frames);
        }
    }
    if (asyncRender) {
        worker.finish();
        queued=worker.delivered;
        skipped+=worker.replaced;
        renderTotal=worker.total;
    }
    const int64_t finished=nowUs();
    tap->stopWatchdog();
    renderer.clear();
    status_t stopped = codec->stop();
    codec.clear();
    client.disconnect();
    if (file) fclose(file);
    if (moonLib) dlclose(moonLib);
    RECORD("result rx=%d in=%d source_returns=%d decoded=%d queued=%d output_returns=%d skipped=%d render_fail=%d "
           "read_status=%d stop=%d first_us=%lld output_span_us=%lld latency_samples=%d "
           "latency_sum_us=%lld latency_max_us=%lld render_submit_sum_us=%lld pts_us=%lld queue_lookahead=1",
           source->received,source->submitted,source->inputReturned,decoded,queued,returned,skipped,renderFailures,
           result,stopped,(long long)(firstOutput ? firstOutput-begin : 0),
           (long long)(firstOutput ? finished-firstOutput : 0),measured,(long long)total,
           (long long)worst,(long long)renderTotal,(long long)lastPts);
    if (receive && !asyncRender) trace->window(lastDelivery,decoded,queued);
    trace->report(decoded);
    tap->reportCredits();
    if (receive) {
        RECORD("live_render rendered=%d render_span_us=%lld",queued,(long long)(lastDelivery-firstDelivery));
        reportLatency(liveLatencies,liveSamples,(frames==0 || frames>1800) ? "live_latency_window" : "live_latency",decoded);
    }
    return decoded;
}
