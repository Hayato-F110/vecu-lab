/* 受信フレームの解析を Rust で書いた版（tests/rust/parse.rs）と、C の版との比較 */
#ifndef RUST_PARSE_H
#define RUST_PARSE_H

#include "SecPdu_Parse.h"

void Rust_Parse(SecPdu_ParseTable table, SecPdu_Frame frame, SecPdu_ParseResult *result);
/* 結果の欄が全部同じか。SecPdu_ParseResult に欄を足したら、ここにも足す */
uint8_t RustParse_IsSame(SecPdu_ParseResult c, SecPdu_ParseResult rust);
/* data の given バイトを、足りない分を 0 にして、長さ length ちょうどの置き場に写す。
 * 始まりの前か、終わりの先を読むと、メモリーの検査（ASan）が止める */
const uint8_t *RustParse_Fence(const uint8_t *data, uint32_t given, uint32_t length);

#endif
