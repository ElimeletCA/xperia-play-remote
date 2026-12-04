#include <jni.h>
#include <pthread.h>
#include <time.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <android/log.h>
#include <Limelight.h>
#include <opus_multistream.h>

#define TAG "XperiaSunshine"
#define AU_LIMIT (512 * 1024)

struct access_unit { unsigned char bytes[AU_LIMIT]; size_t length; uint64_t pts; };
static struct access_unit units[2];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t available = PTHREAD_COND_INITIALIZER;
static pthread_t thread;
static int active, startedOk, connected, closed, needIdr, head, count;
static unsigned accepted, dropped, received;
static char address[64], appVersion[48], gfeVersion[48], rtsp[256];
static STREAM_CONFIGURATION config;
static JavaVM *vm;
static jobject activityRef;
static jmethodID pcmWrite;
static OpusMSDecoder *opus;
static int frameSamples;
static unsigned packets, concealed, pcmFrames, pcmErrors;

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

static int submit(PDECODE_UNIT du) {
    pthread_mutex_lock(&lock);
    ++received;
    if (closed) { pthread_mutex_unlock(&lock); return DR_OK; }
    if (count == 2) {
        dropped += count;
        count = 0;
        needIdr = 1;
    }
    if (needIdr && du->frameType != FRAME_TYPE_IDR) {
        ++dropped;
        pthread_mutex_unlock(&lock);
        return DR_NEED_IDR;
    }
    struct access_unit *slot = &units[(head+count)&1];
    size_t length = 0;
    for (PLENTRY piece=du->bufferList; piece; piece=piece->next) {
        if (piece->length <= 0 || (size_t)piece->length > AU_LIMIT-length) {
            ++dropped;
            needIdr=1;
            pthread_mutex_unlock(&lock);
            return DR_NEED_IDR;
        }
        memcpy(slot->bytes+length,piece->data,piece->length);
        length += piece->length;
    }
    if (!length) {
        ++dropped;
        pthread_mutex_unlock(&lock);
        return DR_NEED_IDR;
    }
    needIdr=0;
    slot->length=length;
    slot->pts=du->presentationTimeUs;
    ++count;
    ++accepted;
    pthread_cond_signal(&available);
    pthread_mutex_unlock(&lock);
    return DR_OK;
}

// One receiver, one producer, and at most two complete queued access units.
__attribute__((visibility("default")))
int xperiaReceiveUnit(void *buffer, unsigned capacity, uint64_t *pts) {
    struct timespec limit;
    clock_gettime(CLOCK_REALTIME,&limit);
    limit.tv_sec+=8;
    pthread_mutex_lock(&lock);
    while (!closed && count == 0)
        if (pthread_cond_timedwait(&available,&lock,&limit) == ETIMEDOUT) {
            pthread_mutex_unlock(&lock);
            return -1;
        }
    if (closed || !count) { pthread_mutex_unlock(&lock); return 0; }
    struct access_unit *unit=&units[head];
    unsigned len=unit->length;
    if (len > capacity) { pthread_mutex_unlock(&lock); return -1; }
    memcpy(buffer,unit->bytes,len);
    *pts=unit->pts;
    head=(head+1)&1;
    --count;
    pthread_mutex_unlock(&lock);
    return len;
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
    decoder.submitDecodeUnit=submit;
    decoder.capabilities=CAPABILITY_DIRECT_SUBMIT;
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
        jbyteArray key,jbyteArray iv,jint bitrate) {
    if (active || (*env)->GetArrayLength(env,key)!=16 || (*env)->GetArrayLength(env,iv)!=16 ||
        bitrate < 1000 || bitrate > 2000 ||
        !setting(env,host,address,sizeof(address)) || !setting(env,version,appVersion,sizeof(appVersion)) ||
        !setting(env,gfe,gfeVersion,sizeof(gfeVersion)) || !setting(env,url,rtsp,sizeof(rtsp))) return -1;
    jclass type=(*env)->GetObjectClass(env,activity);
    pcmWrite=(*env)->GetMethodID(env,type,"writeSunshinePcm","([S)I");
    if (!pcmWrite || (*env)->GetJavaVM(env,&vm)!=JNI_OK) return -1;
    activityRef=(*env)->NewGlobalRef(env,activity);
    if (!activityRef) return -1;
    LiInitializeStreamConfiguration(&config);
    config.width=640; config.height=360; config.fps=30; config.bitrate=bitrate;
    config.packetSize=1024;
    config.streamingRemotely=STREAM_CFG_LOCAL;
    config.supportedVideoFormats=VIDEO_FORMAT_H264;
    config.audioConfiguration=AUDIO_CONFIGURATION_STEREO;
    config.encryptionFlags=ENCFLG_ALL;
    (*env)->GetByteArrayRegion(env,key,0,16,(jbyte*)config.remoteInputAesKey);
    (*env)->GetByteArrayRegion(env,iv,0,16,(jbyte*)config.remoteInputAesIv);
    pthread_mutex_lock(&lock);
    startedOk=connected=closed=head=count=0;
    dropped=accepted=received=0; needIdr=1;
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
    active=0;
    memset(&config,0,sizeof(config));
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
