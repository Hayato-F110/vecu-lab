/* C と Rust の解析の結果の比較 */
#include "rust_parse.h"

bool RustParse_IsSame(SecPdu_ParseResult c, SecPdu_ParseResult rust)
{
    bool same;

    same = (c.status == rust.status) && (c.messageIndex == rust.messageIndex) && (c.counter == rust.counter);
    return same;
}
