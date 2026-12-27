/* 暗号ドライバー。wolfSSL を呼ぶのはここだけ */
#ifndef CRYPTO_H
#define CRYPTO_H

#include "Csm_Types.h"
#include "Std_Types.h"

Std_ReturnType Crypto_Encrypt(const uint8_t *key, Csm_AeadInput in, Csm_AeadOutput out);
Std_ReturnType Crypto_Decrypt(const uint8_t *key, Csm_AeadInput in, uint8_t *output);
Std_ReturnType Crypto_Random(uint8_t *output, uint32_t length);

#endif
