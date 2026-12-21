#include "beeb_crypto.h"

#include <stdlib.h>
#include <string.h>
#include "mbedtls/ecdh.h"
#include "mbedtls/gcm.h"
#include "mbedtls/hkdf.h"
#include "mbedtls/pkcs5.h"

bool beeb_crypto_screen(BeebKeys * k, const char * secret, const char * code)
{
    return mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256, (const unsigned char *) secret, strlen(secret), (const unsigned char *) code, strlen(code), 10000, 32, k->screen_key) == 0;
}

bool beeb_crypto_new_key(BeebKeys * k, BeebRandom rng)
{
    mbedtls_ecp_group g; mbedtls_mpi d; mbedtls_ecp_point q; size_t n;
    mbedtls_ecp_group_init(&g); mbedtls_mpi_init(&d); mbedtls_ecp_point_init(&q);
    bool ok = mbedtls_ecp_group_load(&g, MBEDTLS_ECP_DP_CURVE25519) == 0
        && mbedtls_ecdh_gen_public(&g, &d, &q, rng, NULL) == 0
        && mbedtls_mpi_write_binary_le(&d, k->private_key, 32) == 0
        && mbedtls_ecp_point_write_binary(&g, &q, MBEDTLS_ECP_PF_UNCOMPRESSED, &n, k->public_key, 32) == 0 && n == 32;
    mbedtls_ecp_point_free(&q); mbedtls_mpi_free(&d); mbedtls_ecp_group_free(&g);
    k->ready = ok;
    return ok;
}

char * beeb_crypto_open(const BeebKeys * k, BeebRandom rng, const uint8_t * m, size_t len)
{
    if (!k->ready || len < 32 + 12 + 16 + 2) return NULL;
    uint8_t shared[32], key[32], info[10 + 64];
    memcpy(info, "beeb-ble-1", 10); memcpy(info + 10, k->public_key, 32); memcpy(info + 42, m, 32);

    mbedtls_ecp_group g; mbedtls_mpi d, z; mbedtls_ecp_point q; mbedtls_gcm_context gcm;
    mbedtls_ecp_group_init(&g); mbedtls_mpi_init(&d); mbedtls_mpi_init(&z); mbedtls_ecp_point_init(&q); mbedtls_gcm_init(&gcm);
    size_t text_len = len - 60;
    char * text = calloc(1, text_len + 1);
    bool ok = text != NULL
        && mbedtls_ecp_group_load(&g, MBEDTLS_ECP_DP_CURVE25519) == 0
        && mbedtls_mpi_read_binary_le(&d, k->private_key, 32) == 0
        && mbedtls_ecp_point_read_binary(&g, &q, m, 32) == 0
        && mbedtls_ecdh_compute_shared(&g, &z, &q, &d, rng, NULL) == 0
        && mbedtls_mpi_write_binary_le(&z, shared, 32) == 0
        && mbedtls_hkdf(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), k->screen_key, 32, shared, 32, info, sizeof(info), key, 32) == 0
        && mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, 256) == 0
        && mbedtls_gcm_auth_decrypt(&gcm, text_len, m + 32, 12, NULL, 0, m + len - 16, 16, m + 44, (unsigned char *) text) == 0;
    mbedtls_gcm_free(&gcm); mbedtls_ecp_point_free(&q); mbedtls_mpi_free(&z); mbedtls_mpi_free(&d); mbedtls_ecp_group_free(&g);
    memset(shared, 0, 32); memset(key, 0, 32);
    if (!ok) { free(text); return NULL; }
    return text;
}
