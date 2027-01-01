/* csm_use.h の中身 */
#include "csm_use.h"

#include <string.h>

#include "Csm.h"
#include "Csm_Types.h"

#define ONE_BYTE (1U)

uint8_t CsmUse_IsUsable(uint8_t keyId)
{
    static uint8_t nonce[CSM_NONCE_LENGTH];
    static uint8_t data[1];
    static uint8_t tag[CSM_TAG_LENGTH];
    Csm_AeadInput in;
    Csm_AeadOutput out;
    Std_ReturnType result;
    uint8_t usable;

    in.nonce = nonce;
    in.aad = nonce;
    in.aadLength = CSM_NONCE_LENGTH;
    in.input = data;
    in.inputLength = 1U;
    out.data = data;
    out.tag = tag;
    result = Csm_AeadEncrypt(keyId, in, out);
    if (result == E_OK)
    {
        usable = TRUE;
    }
    else
    {
        usable = FALSE;
    }
    explicit_bzero(nonce, CSM_NONCE_LENGTH);
    explicit_bzero(data, ONE_BYTE);
    explicit_bzero(tag, CSM_TAG_LENGTH);
    return usable;
}
