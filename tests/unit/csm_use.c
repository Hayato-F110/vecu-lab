/* csm_use.h の中身 */
#include "csm_use.h"

#include "Csm.h"
#include "Csm_Types.h"

bool CsmUse_IsUsable(uint8_t keyId)
{
    static uint8_t nonce[CSM_NONCE_LENGTH];
    static uint8_t data[1];
    static uint8_t tag[CSM_TAG_LENGTH];
    static Csm_AeadInput in;
    static Csm_AeadOutput out;
    Std_ReturnType result;
    bool usable;

    in.nonce = nonce;
    in.aad = nonce;
    in.aadLength = CSM_NONCE_LENGTH;
    in.input = data;
    in.inputLength = 1U;
    out.data = data;
    out.tag = tag;
    result = Csm_AeadEncrypt(keyId, in, out);
    usable = (result == E_OK);
    return usable;
}
