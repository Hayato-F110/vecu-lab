/* C と Rust の解析の結果の比較 */
#include "rust_parse.h"

bool RustParse_IsSame(const SecPdu_ParseResult *c, const SecPdu_ParseResult *rust)
{
    return (c->status == rust->status) && (c->messageIndex == rust->messageIndex) &&
           (c->counter == rust->counter);
}
