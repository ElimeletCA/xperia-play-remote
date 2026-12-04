#include <jni.h>
#include <stdio.h>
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

class AnnexBSource : public MediaSource, public MediaBufferObserver {
public:
    AnnexBSource(FILE* file, int width, int height, int fps, int maxFrames)
        : received(0), submitted(0), inputReturned(0), mFile(file), mFormat(new MetaData),
          mSize(0), mHaveNextAud(false), mEof(false), mActive(false), mFps(fps), mMax(maxFrames) {
        pthread_mutex_init(&mTimestamps, NULL);
        memset(mPts, 0, sizeof(mPts));
        memset(mAt, 0, sizeof(mAt));
        mFormat->setCString(kKeyMIMEType, "video/avc");
        mFormat->setInt32(kKeyWidth, width);
        mFormat->setInt32(kKeyHeight, height);
    }
    ~AnnexBSource() { pthread_mutex_destroy(&mTimestamps); }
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
    status_t start(MetaData* = NULL) { mActive = true; return OK; }
    status_t stop() { mActive = false; return OK; }
    sp<MetaData> getFormat() { return mFormat; }
    status_t read(MediaBuffer** out, const ReadOptions* = NULL) {
        *out = NULL;
        if (!mActive || submitted >= mMax) return ERROR_END_OF_STREAM;
        if (!mSize && !readUnit()) return ferror(mFile) ? ERROR_IO : ERROR_END_OF_STREAM;
        MediaBuffer* buffer = new MediaBuffer(mSize);
        memcpy(buffer->data(), mUnit, mSize);
        buffer->set_range(0, mSize);
        const int64_t pts = (mFps == 30 ? submitted * 100000u / 3u : submitted * 50000u / 3u);
        const unsigned slot = submitted & 127;
        {
            pthread_mutex_lock(&mTimestamps);
            mPts[slot] = pts;
            mAt[slot] = nowUs();
            pthread_mutex_unlock(&mTimestamps);
        }
        buffer->meta_data()->setInt64(kKeyTime, pts);
        mSize = 0;
        __sync_add_and_fetch(&submitted, 1);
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
    pthread_mutex_t mTimestamps;
    int64_t mPts[128], mAt[128];
};

extern "C" JNIEXPORT jint JNICALL
Java_org_xperialegacy_remote_RemoteActivity_directOmx(JNIEnv* env, jobject,
        jobject surfaceObject, jstring uri, jint width, jint height, jint fps, jint frames) {
    if (width <= 0 || height <= 0 || (fps != 30 && fps != 60) || frames <= 0 || frames > 900) return BAD_VALUE;
    const char* path = env->GetStringUTFChars(uri, NULL);
    FILE* file = openStream(path);
    env->ReleaseStringUTFChars(uri, path);
    if (!file) { RECORD("open failed errno=%d", errno); return ERROR_IO; }
    const int64_t begin = nowUs();
    sp<AnnexBSource> source = new AnnexBSource(file, width, height, fps, frames);
    if (!source->prepare()) { fclose(file); RECORD("missing SPS/PPS or AUD"); return ERROR_MALFORMED; }
    OMXClient client;
    status_t result = client.connect();
    if (result != OK) { fclose(file); return result; }
    sp<MediaSource> codec = OMXCodec::Create(client.interface(), source->getFormat(),
            false, source, "OMX.qcom.video.decoder.avc", 0);
    if (codec == NULL) { client.disconnect(); fclose(file); RECORD("create failed"); return NO_INIT; }
    result = codec->start();
    RECORD("start status=%d init_us=%lld", result, (long long)(nowUs()-begin));
    sp<ANativeWindow> window = android_Surface_getNativeWindow(env, surfaceObject);
    sp<ISurface> surface;
    if (window != NULL) surface = static_cast<Surface*>(window.get())->getISurface();
    sp<IOMXRenderer> renderer;
    int decoded=0, queued=0, returned=0, skipped=0, renderFailures=0, measured=0;
    int64_t total=0, worst=0, renderTotal=0, lastPts=-1, firstOutput=0;
    while (result == OK && decoded < frames) {
        MediaBuffer* buffer = NULL;
        result = codec->read(&buffer);
        if (result == INFO_FORMAT_CHANGED || (result == OK && renderer == NULL && !renderFailures)) {
            sp<MetaData> fmt = codec->getFormat();
            int32_t w=0, h=0, color=0;
            fmt->findInt32(kKeyWidth, &w);
            fmt->findInt32(kKeyHeight, &h);
            fmt->findInt32(kKeyColorFormat, &color);
            RECORD("format width=%d height=%d color=0x%x", w,h,color);
            renderer.clear();
            IPCThreadState::self()->flushCommands();
            if (surface != NULL && w > 0 && h > 0)
                renderer = client.interface()->createRenderer(surface, "OMX.qcom.video.decoder.avc",
                    (OMX_COLOR_FORMATTYPE)color, w, h, width, height, 0);
            if (renderer == NULL) ++renderFailures;
            if (result == INFO_FORMAT_CHANGED) { result = OK; continue; }
        }
        if (result != OK || !buffer) break;
        if (buffer->range_length()) {
            ++decoded;
            int64_t instant=nowUs(), pts=-1;
            if (!firstOutput) firstOutput=instant;
            buffer->meta_data()->findInt64(kKeyTime, &pts);
            if (pts >= 0) lastPts=pts;
            int64_t at = pts < 0 ? 0 : source->submittedAt(pts);
            if (at && instant >= at) {
                int64_t elapsed = instant-at;
                ++measured; total+=elapsed;
                if (elapsed>worst) worst=elapsed;
            }
            void* id = NULL;
            if (renderer != NULL && buffer->meta_data()->findPointer(kKeyBufferID, &id)) {
                int64_t renderStart=nowUs();
                renderer->render((IOMX::buffer_id)id);
                renderTotal+=nowUs()-renderStart;
                ++queued;
            } else ++skipped;
        }
        buffer->release();
        ++returned;
        if (decoded && (decoded == fps || decoded == 2*fps || decoded == 3*fps || decoded == frames)) RECORD("sample rx=%d in=%d decoded=%d queued=%d pts_us=%lld",
            source->received,source->submitted,decoded,queued,(long long)lastPts);
    }
    const int64_t finished=nowUs();
    renderer.clear();
    status_t stopped = codec->stop();
    codec.clear();
    client.disconnect();
    fclose(file);
    RECORD("result rx=%d in=%d source_returns=%d decoded=%d queued=%d output_returns=%d skipped=%d render_fail=%d "
           "read_status=%d stop=%d first_us=%lld output_span_us=%lld latency_samples=%d "
           "latency_sum_us=%lld latency_max_us=%lld render_submit_sum_us=%lld pts_us=%lld queue_lookahead=1",
           source->received,source->submitted,source->inputReturned,decoded,queued,returned,skipped,renderFailures,
           result,stopped,(long long)(firstOutput ? firstOutput-begin : 0),
           (long long)(firstOutput ? finished-firstOutput : 0),measured,(long long)total,
           (long long)worst,(long long)renderTotal,(long long)lastPts);
    return decoded;
}
