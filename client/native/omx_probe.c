/*
 * Narrow OpenMAX IL probe for this 32-bit firmware. The three callback slots
 * follow OMX_CALLBACKTYPE. This opens and immediately releases a Loaded node;
 * no ports, buffers or state transitions are requested.
 */
extern void *dlopen(const char *, int);
extern void *dlsym(void *, const char *);
extern int dlclose(void *);

typedef unsigned int omx_error;
typedef omx_error (*simple_fn)(void);
typedef omx_error (*enum_fn)(char *, unsigned int, unsigned int);
typedef omx_error (*free_fn)(void *);
typedef struct {
    omx_error (*event)(void *, void *, unsigned int, unsigned int, unsigned int, void *);
    omx_error (*empty)(void *, void *, void *);
    omx_error (*fill)(void *, void *, void *);
} callbacks;

typedef omx_error (*get_fn)(void **, char *, void *, callbacks *);

static omx_error event(void *handle, void *app, unsigned int type, unsigned int a,
                       unsigned int b, void *value) {
    return 0;
}

static omx_error buffer(void *handle, void *app, void *header) {
    return 0;
}

static int same(const char *left, const char *right) {
    while (*left && *left == *right) {
        left++;
        right++;
    }
    return *left == *right;
}

__attribute__((visibility("default")))
long long Java_org_xperialegacy_remote_RemoteActivity_probeOmx(void *env, void *activity) {
    const int RTLD_NOW = 0; /* Gingerbread bionic's 32-bit dlfcn.h value. */
    int flags = 0;
    omx_error status = 0;
    void *stagefright = dlopen("libstagefright.so", RTLD_NOW);
    if (stagefright) {
        flags |= 1;
        dlclose(stagefright);
    }
    void *core = dlopen("libOmxCore.so", RTLD_NOW);
    if (!core) return flags;
    flags |= 2;
    simple_fn init = (simple_fn)dlsym(core, "OMX_Init");
    simple_fn deinit = (simple_fn)dlsym(core, "OMX_Deinit");
    enum_fn list = (enum_fn)dlsym(core, "OMX_ComponentNameEnum");
    get_fn get = (get_fn)dlsym(core, "OMX_GetHandle");
    free_fn drop = (free_fn)dlsym(core, "OMX_FreeHandle");
    if (init && deinit && list && get && drop) {
        flags |= 4;
        if (init() == 0) {
            flags |= 8;
            char target[] = "OMX.qcom.video.decoder.avc";
            char name[128];
            for (unsigned int i = 0; i < 64 && list(name, sizeof(name), i) == 0; ++i) {
                if (same(name, target)) {
                    flags |= 16;
                    break;
                }
            }
            void *handle = 0;
            callbacks cb = { event, buffer, buffer };
            static callbacks live_cb;
            live_cb = cb;
            status = get(&handle, target, 0, &live_cb);
            if (status == 0 && handle) {
                flags |= 32;
                drop(handle);
            }
            deinit();
        }
    }
    dlclose(core);
    return ((unsigned long long) status << 32) | (unsigned int) flags;
}
