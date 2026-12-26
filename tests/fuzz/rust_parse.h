/* 受信フレームの解析を Rust で書いた版（tests/rust/parse.rs）と、C の版との比較 */
#ifndef RUST_PARSE_H
#define RUST_PARSE_H

#include "SecPdu_Parse.h"

void Rust_Parse(const SecPdu_ParseTable *table, const SecPdu_Frame *frame, SecPdu_ParseResult *result);
/* 結果の欄が全部同じか。SecPdu_ParseResult に欄を足したら、ここにも足す */
bool RustParse_IsSame(const SecPdu_ParseResult *c, const SecPdu_ParseResult *rust);

#endif
