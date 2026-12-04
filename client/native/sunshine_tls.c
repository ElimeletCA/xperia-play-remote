#include <jni.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/time.h>

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/ssl.h>

#define IO_TIMEOUT_MS 8000
#define RESPONSE_LIMIT (1024 * 1024)

static int connect_ipv4(mbedtls_net_context *net, const char *hostname, int port) {
    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons((uint16_t)port);
    if (inet_pton(AF_INET, hostname, &address.sin_addr) != 1) return -1;
    net->fd = socket(AF_INET, SOCK_STREAM, 0);
    if (net->fd < 0) return -1;

    int flags = fcntl(net->fd, F_GETFL, 0);
    if (flags < 0 || fcntl(net->fd, F_SETFL, flags | O_NONBLOCK) < 0) return -1;
    if (connect(net->fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
        if (errno != EINPROGRESS) return -1;
        struct pollfd pending = {net->fd, POLLOUT, 0};
        if (poll(&pending, 1, IO_TIMEOUT_MS) <= 0) return -1;
        int error = 0;
        socklen_t length = sizeof(error);
        if (getsockopt(net->fd, SOL_SOCKET, SO_ERROR, &error, &length) < 0 || error) return -1;
    }
    struct timeval timeout = {IO_TIMEOUT_MS / 1000, 0};
    if (setsockopt(net->fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) < 0) return -1;
    return fcntl(net->fd, F_SETFL, flags);
}

JNIEXPORT jbyteArray JNICALL Java_org_xperialegacy_remote_SunshineTls_exchange(
        JNIEnv *env, jclass type, jstring host, jint port, jbyteArray request,
        jbyteArray server_certificate, jbyteArray client_certificate, jbyteArray client_key) {
    (void)type;
    jbyteArray response = NULL;
    jbyte *pinned = NULL, *certificate = NULL, *key = NULL, *outgoing = NULL;
    const char *address = NULL;
    unsigned char *body = NULL;
    mbedtls_net_context net;
    mbedtls_ssl_context tls;
    mbedtls_ssl_config config;
    mbedtls_x509_crt server, client;
    mbedtls_pk_context private_key;
    mbedtls_ctr_drbg_context rng;
    mbedtls_entropy_context entropy;
    mbedtls_net_init(&net);
    mbedtls_ssl_init(&tls);
    mbedtls_ssl_config_init(&config);
    mbedtls_x509_crt_init(&server);
    mbedtls_x509_crt_init(&client);
    mbedtls_pk_init(&private_key);
    mbedtls_ctr_drbg_init(&rng);
    mbedtls_entropy_init(&entropy);

    if (!host || port < 1 || port > 65535 || !request || !server_certificate
        || !client_certificate || !client_key) goto cleanup;
    address = (*env)->GetStringUTFChars(env, host, NULL);
    pinned = (*env)->GetByteArrayElements(env, server_certificate, NULL);
    certificate = (*env)->GetByteArrayElements(env, client_certificate, NULL);
    key = (*env)->GetByteArrayElements(env, client_key, NULL);
    outgoing = (*env)->GetByteArrayElements(env, request, NULL);
    body = malloc(RESPONSE_LIMIT);
    if (!address || !pinned || !certificate || !key || !outgoing || !body) goto cleanup;

    size_t pin_length = (*env)->GetArrayLength(env, server_certificate);
    if (mbedtls_ctr_drbg_seed(&rng, mbedtls_entropy_func, &entropy, NULL, 0)
        || mbedtls_x509_crt_parse_der(&server, (unsigned char *)pinned, pin_length)
        || mbedtls_x509_crt_parse_der(&client, (unsigned char *)certificate,
                                     (*env)->GetArrayLength(env, client_certificate))
        || mbedtls_pk_parse_key(&private_key, (unsigned char *)key, (*env)->GetArrayLength(env, client_key),
                               NULL, 0, mbedtls_ctr_drbg_random, &rng)
        || mbedtls_ssl_config_defaults(&config, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                       MBEDTLS_SSL_PRESET_DEFAULT)) goto cleanup;

    mbedtls_ssl_conf_min_tls_version(&config, MBEDTLS_SSL_VERSION_TLS1_2);
    mbedtls_ssl_conf_authmode(&config, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&config, &server, NULL);
    mbedtls_ssl_conf_rng(&config, mbedtls_ctr_drbg_random, &rng);
    mbedtls_ssl_conf_read_timeout(&config, IO_TIMEOUT_MS);
    if (mbedtls_ssl_conf_own_cert(&config, &client, &private_key)
        || mbedtls_ssl_setup(&tls, &config)
        || mbedtls_ssl_set_hostname(&tls, NULL)
        || connect_ipv4(&net, address, port)) goto cleanup;
    mbedtls_ssl_set_bio(&tls, &net, mbedtls_net_send, NULL, mbedtls_net_recv_timeout);
    if (mbedtls_ssl_handshake(&tls) != 0 || mbedtls_ssl_get_verify_result(&tls) != 0) goto cleanup;
    const mbedtls_x509_crt *peer = mbedtls_ssl_get_peer_cert(&tls);
    if (!peer || peer->raw.len != pin_length || memcmp(peer->raw.p, pinned, pin_length)) goto cleanup;

    size_t sent = 0, request_length = (*env)->GetArrayLength(env, request);
    while (sent < request_length) {
        int result = mbedtls_ssl_write(&tls, (unsigned char *)outgoing + sent, request_length - sent);
        if (result <= 0) goto cleanup;
        sent += (size_t)result;
    }
    size_t size = 0;
    while (size < RESPONSE_LIMIT) {
        int count = mbedtls_ssl_read(&tls, body + size, RESPONSE_LIMIT - size);
        if (count == 0 || count == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) break;
        if (count < 0) goto cleanup;
        size += (size_t)count;
    }
    if (size == RESPONSE_LIMIT) goto cleanup;
    response = (*env)->NewByteArray(env, (jsize)size);
    if (response) (*env)->SetByteArrayRegion(env, response, 0, (jsize)size, (jbyte *)body);

cleanup:
    free(body);
    if (outgoing) (*env)->ReleaseByteArrayElements(env, request, outgoing, JNI_ABORT);
    if (key) (*env)->ReleaseByteArrayElements(env, client_key, key, JNI_ABORT);
    if (certificate) (*env)->ReleaseByteArrayElements(env, client_certificate, certificate, JNI_ABORT);
    if (pinned) (*env)->ReleaseByteArrayElements(env, server_certificate, pinned, JNI_ABORT);
    if (address) (*env)->ReleaseStringUTFChars(env, host, address);
    mbedtls_ssl_free(&tls);
    mbedtls_ssl_config_free(&config);
    mbedtls_pk_free(&private_key);
    mbedtls_x509_crt_free(&client);
    mbedtls_x509_crt_free(&server);
    mbedtls_ctr_drbg_free(&rng);
    mbedtls_entropy_free(&entropy);
    mbedtls_net_free(&net);
    return response;
}
