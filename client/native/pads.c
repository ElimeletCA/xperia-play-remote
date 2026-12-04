#include <android/native_activity.h>
#include <stdlib.h>

struct input_state {
    AInputQueue *queue;
    jmethodID key_method;
    jmethodID pad_method;
};

static int read_events(int fd, int events, void *data) {
    ANativeActivity *activity = data;
    struct input_state *state = activity->instance;
    AInputQueue *queue = state->queue;
    JNIEnv *env = activity->env;
    AInputEvent *event;
    for (unsigned int batch = 0; batch < 16 && queue &&
         AInputQueue_getEvent(queue, &event) >= 0; ++batch) {
        if (AInputQueue_preDispatchEvent(queue, event)) continue;
        int handled = 0;
        int type = AInputEvent_getType(event);
        int source = AInputEvent_getSource(event);
        if (type == AINPUT_EVENT_TYPE_KEY) {
            const int key = AKeyEvent_getKeyCode(event);
            handled = (*env)->CallBooleanMethod(env, activity->clazz, state->key_method, key,
                AKeyEvent_getScanCode(event), AKeyEvent_getAction(event));
        } else if (type == AINPUT_EVENT_TYPE_MOTION && (source & 0x00100008) == 0x00100008) {
            const size_t count = AMotionEvent_getPointerCount(event);
            const int action = AMotionEvent_getAction(event);
            const int masked = action & AMOTION_EVENT_ACTION_MASK;
            int ids[2] = {-1, -1};
            float x[2] = {0, 0}, y[2] = {0, 0};
            int active = 0;
            if (masked != AMOTION_EVENT_ACTION_UP && masked != AMOTION_EVENT_ACTION_CANCEL) {
                for (size_t i = 0; i < count && active < 2; ++i) {
                    if (masked == AMOTION_EVENT_ACTION_POINTER_UP &&
                        i == (size_t)(action >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT)) continue;
                    ids[active] = AMotionEvent_getPointerId(event, i);
                    x[active] = AMotionEvent_getX(event, i);
                    y[active] = AMotionEvent_getY(event, i);
                    ++active;
                }
            }
            (*env)->CallVoidMethod(env, activity->clazz, state->pad_method, action, source,
                                   ids[0], x[0], y[0], ids[1], x[1], y[1], active);
            handled = 1;
        }
        AInputQueue_finishEvent(queue, event, handled);
    }
    return 1;
}

static void connect(ANativeActivity *activity, AInputQueue *new_queue) {
    struct input_state *state = activity->instance;
    state->queue = new_queue;
    AInputQueue_attachLooper(new_queue, ALooper_forThread(), ALOOPER_POLL_CALLBACK,
                            read_events, activity);
}

static void disconnect(ANativeActivity *activity, AInputQueue *old_queue) {
    struct input_state *state = activity->instance;
    AInputQueue_detachLooper(old_queue);
    if (old_queue == state->queue) state->queue = 0;
}

static void destroy(ANativeActivity *activity) {
    struct input_state *state = activity->instance;
    if (state->queue) AInputQueue_detachLooper(state->queue);
    free(state);
}

__attribute__((visibility("default")))
void ANativeActivity_onCreate(ANativeActivity *activity, void *state, size_t size) {
    JNIEnv *env = activity->env;
    jclass clazz = (*env)->GetObjectClass(env, activity->clazz);
    struct input_state *input = calloc(1, sizeof(*input));
    if (!input) return;
    input->key_method = (*env)->GetMethodID(env, clazz, "reportKey", "(III)Z");
    input->pad_method = (*env)->GetMethodID(env, clazz, "reportPads", "(IIIFFIFFI)V");
    if (input->key_method && input->pad_method) {
        activity->instance = input;
        activity->callbacks->onInputQueueCreated = connect;
        activity->callbacks->onInputQueueDestroyed = disconnect;
        activity->callbacks->onDestroy = destroy;
        jmethodID ready = (*env)->GetMethodID(env, clazz, "reportReady", "()V");
        if (ready) (*env)->CallVoidMethod(env, activity->clazz, ready);
    } else free(input);
}
