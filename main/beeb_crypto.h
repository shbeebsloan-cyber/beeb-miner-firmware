#ifndef BEEB_CRYPTO_H_
#define BEEB_CRYPTO_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Encryption for setup over Bluetooth. No ESP-IDF in here, so beeb-release/crypto_test.sh can run it
// on a computer against the app's own code.
typedef struct { uint8_t screen_key[32], private_key[32], public_key[32]; bool ready; } BeebKeys;
typedef int (*BeebRandom)(void * ctx, unsigned char * out, size_t len);

/** Turns the secret on the screen into a key. Slow on purpose. */
bool beeb_crypto_screen(BeebKeys * k, const char * secret, const char * code);
bool beeb_crypto_new_key(BeebKeys * k, BeebRandom rng);
/** message: the app's public key (32), nonce (12), encrypted text, tag (16). NULL unless it is genuine; free() the text. */
char * beeb_crypto_open(const BeebKeys * k, BeebRandom rng, const uint8_t * message, size_t len);

#endif
