#include <jni.h>
#include <malloc.h>
#include <errno.h>
#include <string.h>
#include <time.h>
#include <enet/enet.h>
#include <Limelight.h>
#include <psa/crypto.h>

int xperia_posix_memalign(void **output, size_t alignment, size_t size) {
    if (alignment < sizeof(void*) || (alignment & (alignment - 1))) return EINVAL;
    void *data = memalign(alignment, size ? size : 1);
    if (!data) return ENOMEM;
    *output = data;
    return 0;
}

JNIEXPORT jint JNICALL Java_org_xperialegacy_remote_RemoteActivity_probeMoonlight(
        JNIEnv *env, jobject activity) {
    int flags = 0;
    STREAM_CONFIGURATION config;
    SERVER_INFORMATION server;
    DECODER_RENDERER_CALLBACKS decoder;
    LiInitializeStreamConfiguration(&config);
    LiInitializeServerInformation(&server);
    LiInitializeVideoCallbacks(&decoder);
    const uint64_t start = LiGetMicroseconds();
    const struct timespec delay = {0, 10000000};
    nanosleep(&delay, NULL);
    if (LiGetStageName(0) && LiGetMicroseconds() > start) flags |= 1;
    if (enet_initialize() == 0) {
        ENetSocket udp = enet_socket_create(AF_INET, ENET_SOCKET_TYPE_DATAGRAM);
        if (udp != ENET_SOCKET_NULL) {
            ENetAddress loopback;
            memset(&loopback, 0, sizeof(loopback));
            struct sockaddr_in addr;
            memset(&addr, 0, sizeof(addr));
            addr.sin_family = AF_INET;
            addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            if (enet_address_set_address(&loopback, (struct sockaddr*)&addr, sizeof(addr)) == 0 &&
                enet_socket_bind(udp, &loopback) == 0) flags |= 2;
            enet_socket_destroy(udp);
        }
        enet_deinitialize();
    }
    if (psa_crypto_init() != PSA_SUCCESS) return flags;
    flags |= 4;
    unsigned char key[16], nonce[12];
    if (psa_generate_random(key, sizeof(key)) != PSA_SUCCESS ||
        psa_generate_random(nonce, sizeof(nonce)) != PSA_SUCCESS) return flags;
    flags |= 8;
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attr, PSA_KEY_TYPE_AES);
    psa_set_key_bits(&attr, 128);
    psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_ENCRYPT | PSA_KEY_USAGE_DECRYPT);
    psa_set_key_algorithm(&attr, PSA_ALG_GCM);
    mbedtls_svc_key_id_t id;
    psa_status_t imported = psa_import_key(&attr, key, sizeof(key), &id);
    volatile unsigned char *erase = key;
    for (unsigned i = 0; i < sizeof(key); ++i) erase[i] = 0;
    psa_reset_key_attributes(&attr);
    if (imported != PSA_SUCCESS) return flags;
    const unsigned char msg[] = {1, 7, 42}, associated[] = {90};
    unsigned char encrypted[sizeof(msg)+16], plain[sizeof(encrypted)];
    size_t cipherLen=0, plainLen=0;
    if (psa_aead_encrypt(id, PSA_ALG_GCM, nonce, sizeof(nonce), associated, sizeof(associated),
                         msg, sizeof(msg), encrypted, sizeof(encrypted), &cipherLen) == PSA_SUCCESS
        && cipherLen == sizeof(encrypted)
        && psa_aead_decrypt(id, PSA_ALG_GCM, nonce, sizeof(nonce), associated, sizeof(associated),
                            encrypted, cipherLen, plain, sizeof(plain), &plainLen) == PSA_SUCCESS
        && plainLen == sizeof(msg) && !memcmp(msg, plain, plainLen)) {
        flags |= 16;
        encrypted[cipherLen-1] ^= 1;
        if (psa_aead_decrypt(id, PSA_ALG_GCM, nonce, sizeof(nonce), associated, sizeof(associated),
                             encrypted, cipherLen, plain, sizeof(plain), &plainLen)
            == PSA_ERROR_INVALID_SIGNATURE) flags |= 32;
    }
    psa_destroy_key(id);
    return flags;
}
