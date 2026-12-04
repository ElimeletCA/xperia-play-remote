#include <jni.h>
#include <pthread.h>
#include <time.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <android/log.h>
#include <Limelight.h>
#include <opus_multistream.h>

#define TAG "XperiaSunshine"
#define AU_LIMIT (512 * 1024)

struct access_unit { unsigned char bytes[AU_LIMIT]; size_t length; uint64_t pts, assembled, serial; };
static struct access_unit units[2];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t available = PTHREAD_COND_INITIALIZER;
static pthread_t thread;
static int active, startedOk, connected, closed, draining, needIdr, head, count;
static unsigned accepted, dropped, received;
static unsigned firstFrame, lastFrame, absentFrames, maxQueue, idrFrames, handedOff;
static unsigned minAuBytes, maxAuBytes, maxFragments, lastIdr, minGop, maxGop;
static unsigned fecShards, fecAttemptsFailed, coreIdrRequests, appIdrResponses, bSlices, maxSlices;
static uint64_t firstArrival,lastArrival,firstPts,lastPts,lastIdrRequest;
static char address[64], appVersion[48], gfeVersion[48], rtsp[256];
static STREAM_CONFIGURATION config;
static unsigned requestedSlices;
static JavaVM *vm;
static jobject activityRef;
static jmethodID pcmWrite;
static OpusMSDecoder *opus;
static int frameSamples;
static unsigned packets, concealed, pcmFrames, pcmErrors;

static uint64_t monotonicUs(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC,&now);
    return (uint64_t)now.tv_sec*1000000+now.tv_nsec/1000;
}

// The first two unsigned Exp-Golomb fields are first_mb_in_slice and slice_type.
static int ue(const unsigned char *rbsp, unsigned size, unsigned *bit) {
    unsigned zeros=0, value=1;
    while (*bit < size*8 && !(rbsp[*bit/8] & (128>>(*bit%8)))) {
        ++*bit;
        if (++zeros>16) return -1;
    }
    if (*bit+zeros>=size*8) return -1;
    ++*bit;
    while (zeros--) {
        value=(value<<1)|((rbsp[*bit/8]>>(7-(*bit%8)))&1);
        ++*bit;
    }
    return value-1;
}

static void inspectAccessUnit(const unsigned char *data, size_t size) {
    size_t previous=0;
    unsigned slices=0;
    for (size_t i=2; i<=size; ++i) {
        if (i!=size && (data[i]!=1 || data[i-1] || data[i-2])) continue;
        size_t end=i==size ? size : i-2;
        if (previous && end>previous) {
            unsigned type=data[previous]&31;
            if (type==1 || type==5) {
                ++slices;
                unsigned char rbsp[12];
                unsigned n=0, zeros=0, bit=0;
                for (size_t j=previous+1;j<end && n<sizeof(rbsp);++j) {
                    if (zeros==2 && data[j]==3) { zeros=0; continue; }
                    rbsp[n++]=data[j];
                    zeros=data[j]==0 ? zeros+1 : 0;
                }
                if (ue(rbsp,n,&bit)>=0) {
                    int slice=ue(rbsp,n,&bit);
                    if (slice>=0 && slice%5==1) ++bSlices;
                }
            } else if ((type==7 || type==8) && idrFrames<=1 && end-previous<=128) {
                char hex[257];
                const char digits[]="0123456789abcdef";
                size_t n=end-previous;
                while (n>1 && !data[previous+n-1]) --n;
                for (size_t j=0;j<n;++j) {
                    hex[2*j]=digits[data[previous+j]>>4];
                    hex[2*j+1]=digits[data[previous+j]&15];
                }
                hex[n*2]=0;
                __android_log_print(ANDROID_LOG_INFO,TAG,"avc_parameter_set type=%u bytes=%u hex=%s",
                                    type,(unsigned)n,hex);
            }
        }
        previous=i+1;
    }
    if (slices>maxSlices) maxSlices=slices;
}

static void coreLog(const char *format, ...) {
    if (strncmp(format,"Recovered ",10) && strncmp(format,"Unrecoverable ",14) &&
        strncmp(format,"IDR frame request sent",22) && strncmp(format,"Network dropped ",16) &&
        strncmp(format,"No audio traffic",16)) return;
    char message[320];
    va_list args;
    va_start(args,format);
    vsnprintf(message,sizeof(message),format,args);
    va_end(args);
    unsigned shards;
    if (sscanf(message,"Recovered %u video data shards",&shards)==1)
        __sync_add_and_fetch(&fecShards,shards);
    if (!strncmp(message,"Unrecoverable ",14)) __sync_add_and_fetch(&fecAttemptsFailed,1);
    if (!strncmp(message,"IDR frame request sent",22)) __sync_add_and_fetch(&coreIdrRequests,1);
    __android_log_print(ANDROID_LOG_INFO,TAG,"moonlight %s",message);
}

static int audioInit(int layout, const POPUS_MULTISTREAM_CONFIGURATION format, void *ctx, int flags) {
    int error;
    if (format->channelCount != 2 || format->sampleRate != 48000 ||
        format->samplesPerFrame <= 0 || format->samplesPerFrame > 5760) return -1;
    frameSamples = format->samplesPerFrame;
    packets = concealed = pcmFrames = pcmErrors = 0;
    opus = opus_multistream_decoder_create(format->sampleRate, format->channelCount,
        format->streams, format->coupledStreams, format->mapping, &error);
    return error;
}

static void audioDecode(char *data, int length) {
    int16_t pcm[11520];
    int frames = opus_multistream_decode(opus, (const unsigned char *)data, length, pcm, frameSamples, 0);
    if (data) ++packets;
    else ++concealed;
    if (frames <= 0) { ++pcmErrors; return; }
    JNIEnv *env;
    int attach = (*vm)->GetEnv(vm, (void **)&env, JNI_VERSION_1_4) == JNI_EDETACHED;
    if (attach && (*vm)->AttachCurrentThread(vm, &env, NULL) != JNI_OK) { ++pcmErrors; return; }
    jshortArray samples = (*env)->NewShortArray(env, frames * 2);
    if (samples) {
        (*env)->SetShortArrayRegion(env, samples, 0, frames * 2, pcm);
        jint written = (*env)->CallIntMethod(env, activityRef, pcmWrite, samples);
        if (written == frames * 2) pcmFrames += frames;
        else ++pcmErrors;
        (*env)->DeleteLocalRef(env, samples);
    } else ++pcmErrors;
    if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); ++pcmErrors; }
    if (attach) (*vm)->DetachCurrentThread(vm);
    if (packets && packets % 500 == 0 && data)
        __android_log_print(ANDROID_LOG_INFO,TAG,"audio opus_packets=%u concealed=%u pcm_frames=%u errors=%u",
                            packets,concealed,pcmFrames,pcmErrors);
}

static void audioCleanup(void) {
    opus_multistream_decoder_destroy(opus);
    opus = NULL;
    __android_log_print(ANDROID_LOG_INFO,TAG,"audio_end opus_packets=%u concealed=%u pcm_frames=%u errors=%u",
                        packets,concealed,pcmFrames,pcmErrors);
}

static int discardAndResync(uint64_t arrival) {
    ++dropped;
    if (!lastIdrRequest || arrival-lastIdrRequest>=500000) {
        lastIdrRequest=arrival;
        ++appIdrResponses;
        return DR_NEED_IDR;
    }
    return DR_OK;
}

static int submit(PDECODE_UNIT du) {
    uint64_t arrival=monotonicUs();
    unsigned frame=(unsigned)du->frameNumber;
    pthread_mutex_lock(&lock);
    if (closed || draining) { pthread_mutex_unlock(&lock); return DR_OK; }
    if (!received) { firstFrame=frame; firstPts=du->presentationTimeUs; firstArrival=arrival; }
    else if (frame>lastFrame && frame-lastFrame>1) absentFrames+=frame-lastFrame-1;
    lastFrame=frame;
    lastPts=du->presentationTimeUs;
    lastArrival=arrival;
    ++received;
    if (du->frameType==FRAME_TYPE_IDR) {
        if (idrFrames && frame>lastIdr) {
            unsigned gop=frame-lastIdr;
            if (!minGop || gop<minGop) minGop=gop;
            if (gop>maxGop) maxGop=gop;
        }
        lastIdr=frame;
        ++idrFrames;
    }
    if (received%90==0)
        __android_log_print(ANDROID_LOG_INFO,TAG,
            "video_sample us=%llu frame=%u pts_us=%llu complete=%u absent=%u accepted=%u dropped=%u fec=%u host_us=%u",
            (unsigned long long)arrival,frame,(unsigned long long)lastPts,received,absentFrames,accepted,dropped,
            __sync_add_and_fetch(&fecShards,0),du->frameHostProcessingLatency*100u);
    if (count == 2) {
        dropped += count;
        count = 0;
        needIdr = 1;
    }
    if (needIdr && du->frameType != FRAME_TYPE_IDR) {
        int result=discardAndResync(arrival);
        pthread_mutex_unlock(&lock);
        return result;
    }
    struct access_unit *slot = &units[(head+count)&1];
    size_t length = 0;
    unsigned fragments=0;
    for (PLENTRY piece=du->bufferList; piece; piece=piece->next) {
        if (piece->length <= 0 || (size_t)piece->length > AU_LIMIT-length) {
            needIdr=1;
            int result=discardAndResync(arrival);
            pthread_mutex_unlock(&lock);
            return result;
        }
        memcpy(slot->bytes+length,piece->data,piece->length);
        length += piece->length;
        ++fragments;
    }
    if (!length) {
        needIdr=1;
        int result=discardAndResync(arrival);
        pthread_mutex_unlock(&lock);
        return result;
    }
    needIdr=0;
    lastIdrRequest=0;
    slot->length=length;
    slot->pts=du->presentationTimeUs;
    slot->assembled=arrival;
    slot->serial=received;
    if (!minAuBytes || length<minAuBytes) minAuBytes=length;
    if (length>maxAuBytes) maxAuBytes=length;
    if (fragments>maxFragments) maxFragments=fragments;
    inspectAccessUnit(slot->bytes,length);
    ++count;
    if ((unsigned)count>maxQueue) maxQueue=count;
    ++accepted;
    pthread_cond_signal(&available);
    pthread_mutex_unlock(&lock);
    return DR_OK;
}

// One receiver, one producer, and at most two complete queued access units.
__attribute__((visibility("default")))
int xperiaReceiveUnit(void *buffer, unsigned capacity, uint64_t *pts, uint64_t *assembled, uint64_t *serial, unsigned *queue) {
    struct timespec limit;
    clock_gettime(CLOCK_REALTIME,&limit);
    limit.tv_sec+=8;
    pthread_mutex_lock(&lock);
    while (!closed && !draining && count == 0)
        if (pthread_cond_timedwait(&available,&lock,&limit) == ETIMEDOUT) {
            pthread_mutex_unlock(&lock);
            return -1;
        }
    if (closed || draining || !count) { pthread_mutex_unlock(&lock); return 0; }
    struct access_unit *unit=&units[head];
    unsigned len=unit->length;
    if (len > capacity) { pthread_mutex_unlock(&lock); return -1; }
    memcpy(buffer,unit->bytes,len);
    *pts=unit->pts;
    *assembled=unit->assembled;
    *serial=unit->serial;
    *queue=count;
    head=(head+1)&1;
    --count;
    ++handedOff;
    pthread_mutex_unlock(&lock);
    return len;
}

__attribute__((visibility("default")))
void xperiaFinishInput(void) {
    pthread_mutex_lock(&lock);
    draining=1;
    pthread_mutex_unlock(&lock);
}

__attribute__((visibility("default")))
void xperiaAbortInput(void) {
    pthread_mutex_lock(&lock);
    draining=1;
    pthread_cond_broadcast(&available);
    pthread_mutex_unlock(&lock);
}

static void end(int result) {
    pthread_mutex_lock(&lock);
    __android_log_print(ANDROID_LOG_INFO,TAG,"connection_closed status=%d received=%u accepted=%u dropped=%u",
                        result,received,accepted,dropped);
    closed=1;
    connected=0;
    pthread_cond_broadcast(&available);
    pthread_mutex_unlock(&lock);
}
static void stageFailed(int stage,int error) {
    __android_log_print(ANDROID_LOG_WARN,TAG,"stage_failed stage=%d status=%d",stage,error);
}
static void stageDone(int stage) {
    __android_log_print(ANDROID_LOG_INFO,TAG,"stage_complete stage=%d",stage);
}
static void *run(void *unused) {
    SERVER_INFORMATION server;
    CONNECTION_LISTENER_CALLBACKS connection;
    DECODER_RENDERER_CALLBACKS decoder;
    AUDIO_RENDERER_CALLBACKS audio;
    LiInitializeServerInformation(&server);
    LiInitializeConnectionCallbacks(&connection);
    LiInitializeVideoCallbacks(&decoder);
    LiInitializeAudioCallbacks(&audio);
    server.address=address;
    server.serverInfoAppVersion=appVersion;
    server.serverInfoGfeVersion=gfeVersion;
    server.rtspSessionUrl=rtsp;
    server.serverCodecModeSupport=SCM_H264;
    connection.stageFailed=stageFailed;
    connection.stageComplete=stageDone;
    connection.connectionTerminated=end;
    connection.logMessage=coreLog;
    decoder.submitDecodeUnit=submit;
    decoder.capabilities=CAPABILITY_DIRECT_SUBMIT | CAPABILITY_SLICES_PER_FRAME(requestedSlices);
    audio.init=audioInit;
    audio.decodeAndPlaySample=audioDecode;
    audio.cleanup=audioCleanup;
    audio.capabilities=CAPABILITY_SUPPORTS_ARBITRARY_AUDIO_DURATION;
    int status=LiStartConnection(&server,&config,&connection,&decoder,&audio,NULL,0,NULL,0);
    pthread_mutex_lock(&lock);
    startedOk=status==0;
    connected=startedOk && !closed;
    pthread_mutex_unlock(&lock);
    __android_log_print(ANDROID_LOG_INFO,TAG,"session_start status=%d",status);
    if (!status) {
        int arrival=LiSendControllerArrivalEvent(0,1,LI_CTYPE_XBOX,0xf33f,LI_CCAP_ANALOG_TRIGGERS);
        __android_log_print(ANDROID_LOG_INFO,TAG,"controller_arrival status=%d",arrival);
    }
    if (status) end(status);
    return NULL;
}

static int setting(JNIEnv *env,jstring value,char *dest,size_t max) {
    const char *str=(*env)->GetStringUTFChars(env,value,NULL);
    if (!str) return 0;
    size_t len=strlen(str);
    if (len<max) memcpy(dest,str,len+1);
    (*env)->ReleaseStringUTFChars(env,value,str);
    return len<max;
}

JNIEXPORT jint JNICALL Java_org_xperialegacy_remote_RemoteActivity_openSunshine(
        JNIEnv *env,jobject activity,jstring host,jstring version,jstring gfe,jstring url,
        jbyteArray key,jbyteArray iv,jint bitrate,jint width,jint height,jint slices) {
    if (active || (*env)->GetArrayLength(env,key)!=16 || (*env)->GetArrayLength(env,iv)!=16 ||
        bitrate < 1000 || bitrate > 5000 ||
        (slices!=1 && slices!=4) ||
        !((width==640 && height==360) || (width==854 && height==480)) ||
        !setting(env,host,address,sizeof(address)) || !setting(env,version,appVersion,sizeof(appVersion)) ||
        !setting(env,gfe,gfeVersion,sizeof(gfeVersion)) || !setting(env,url,rtsp,sizeof(rtsp))) return -1;
    jclass type=(*env)->GetObjectClass(env,activity);
    pcmWrite=(*env)->GetMethodID(env,type,"writeSunshinePcm","([S)I");
    if (!pcmWrite || (*env)->GetJavaVM(env,&vm)!=JNI_OK) return -1;
    activityRef=(*env)->NewGlobalRef(env,activity);
    if (!activityRef) return -1;
    LiInitializeStreamConfiguration(&config);
    config.width=width; config.height=height; config.fps=30; config.bitrate=bitrate;
    requestedSlices=slices;
    config.packetSize=1024;
    config.streamingRemotely=STREAM_CFG_LOCAL;
    config.supportedVideoFormats=VIDEO_FORMAT_H264;
    config.audioConfiguration=AUDIO_CONFIGURATION_STEREO;
    config.encryptionFlags=ENCFLG_ALL;
    (*env)->GetByteArrayRegion(env,key,0,16,(jbyte*)config.remoteInputAesKey);
    (*env)->GetByteArrayRegion(env,iv,0,16,(jbyte*)config.remoteInputAesIv);
    pthread_mutex_lock(&lock);
    startedOk=connected=closed=draining=head=count=0;
    dropped=accepted=received=0; needIdr=1;
    firstFrame=lastFrame=absentFrames=maxQueue=idrFrames=handedOff=0;
    minAuBytes=maxAuBytes=maxFragments=lastIdr=minGop=maxGop=0;
    fecShards=fecAttemptsFailed=coreIdrRequests=appIdrResponses=bSlices=maxSlices=0;
    firstArrival=lastArrival=firstPts=lastPts=lastIdrRequest=0;
    pthread_mutex_unlock(&lock);
    active=pthread_create(&thread,NULL,run,NULL)==0;
    if (!active) (*env)->DeleteGlobalRef(env,activityRef);
    return active ? 0 : -1;
}

JNIEXPORT void JNICALL Java_org_xperialegacy_remote_RemoteActivity_closeSunshine(
        JNIEnv *env,jobject activity) {
    if (!active) return;
    pthread_mutex_lock(&lock);
    closed=1;
    int sendNeutral=connected;
    pthread_cond_broadcast(&available);
    pthread_mutex_unlock(&lock);
    if (sendNeutral) LiSendMultiControllerEvent(0,1,0,0,0,0,0,0,0);
    else LiInterruptConnection();
    pthread_join(thread,NULL);
    if (startedOk) LiStopConnection();
    (*env)->DeleteGlobalRef(env,activityRef);
    __android_log_print(ANDROID_LOG_INFO,TAG,"session_end received=%u accepted=%u dropped=%u",
                        received,accepted,dropped);
    __android_log_print(ANDROID_LOG_INFO,TAG,
        "video_end complete=%u first=%u last=%u absent=%u input=%u queue=%u/%u span_us=%llu pts_span_us=%llu",
        received,firstFrame,lastFrame,absentFrames,handedOff,count,maxQueue,
        (unsigned long long)(lastArrival-firstArrival),(unsigned long long)(lastPts>=firstPts ? lastPts-firstPts : 0));
    __android_log_print(ANDROID_LOG_INFO,TAG,
        "avc_end idr=%u gop_min=%u gop_max=%u b_slices=%u max_slices=%u au_min=%u au_max=%u max_fragments=%u fec_shards=%u fec_unrecoverable=%u idr_sent=%u idr_local=%u",
        idrFrames,minGop,maxGop,bSlices,maxSlices,minAuBytes,maxAuBytes,maxFragments,fecShards,
        fecAttemptsFailed,coreIdrRequests,appIdrResponses);
    active=0;
    memset(&config,0,sizeof(config));
}

JNIEXPORT void JNICALL Java_org_xperialegacy_remote_RemoteActivity_requestSunshineStop(
        JNIEnv *env,jobject activity) {
    pthread_mutex_lock(&lock);
    draining=1;
    count=0;
    pthread_cond_broadcast(&available);
    pthread_mutex_unlock(&lock);
}

JNIEXPORT void JNICALL Java_org_xperialegacy_remote_RemoteActivity_sunshinePad(
        JNIEnv *env,jobject activity,jint buttons,jint lt,jint rt,jint lx,jint ly,jint rx,jint ry) {
    pthread_mutex_lock(&lock);
    int ready=connected && !closed;
    pthread_mutex_unlock(&lock);
    if (ready) {
        int status=LiSendMultiControllerEvent(0,1,buttons,lt,rt,lx,ly,rx,ry);
        __android_log_print(ANDROID_LOG_DEBUG,TAG,"controller buttons=0x%x lt=%d rt=%d sticks=%d,%d,%d,%d status=%d",
                            buttons,lt,rt,lx,ly,rx,ry,status);
    }
}

JNIEXPORT jint JNICALL Java_org_xperialegacy_remote_RemoteActivity_sunshineLoginKey(
        JNIEnv *env, jobject activity, jint key) {
    if (!((key >= 0x30 && key <= 0x39) || key == 0x08 || key == 0x0d)) return -1;
    pthread_mutex_lock(&lock);
    int ready = connected && !closed && !draining;
    pthread_mutex_unlock(&lock);
    if (!ready) return -1;
    int down = LiSendKeyboardEvent((short)key, KEY_ACTION_DOWN, 0);
    int up = LiSendKeyboardEvent((short)key, KEY_ACTION_UP, 0);
    return down != 0 ? down : up;
}

JNIEXPORT void JNICALL Java_org_xperialegacy_remote_RemoteActivity_sunshineMouseMove(
        JNIEnv *env, jobject activity, jint dx, jint dy) {
    pthread_mutex_lock(&lock);
    int ready = connected && !closed && !draining;
    pthread_mutex_unlock(&lock);
    if (ready) LiSendMouseMoveEvent((short)dx, (short)dy);
}

JNIEXPORT void JNICALL Java_org_xperialegacy_remote_RemoteActivity_sunshineMouseButton(
        JNIEnv *env, jobject activity, jint button, jboolean pressed) {
    if (button != BUTTON_LEFT && button != BUTTON_RIGHT) return;
    pthread_mutex_lock(&lock);
    int ready = connected && !closed && !draining;
    pthread_mutex_unlock(&lock);
    if (ready) LiSendMouseButtonEvent(pressed ? BUTTON_ACTION_PRESS : BUTTON_ACTION_RELEASE, button);
}
