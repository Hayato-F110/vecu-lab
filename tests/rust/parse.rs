//! bsw/secpdu/SecPdu_Parse.c と同じ解析を、Rust で書いたもの。ECU には入れない。比べる試験だけが使う。
//! 比べた結果は docs/c-and-rust.md
#![no_std]
#![deny(warnings, unsafe_op_in_unsafe_fn)]

const COUNTER_LENGTH: usize = 8;
const TAG_LENGTH: usize = 16;

/// C の SecPdu_ParseEntry と同じ並び
#[repr(C)]
pub struct Entry {
    can_id: u32,
    payload_length: u8,
    is_tx: bool,
}

/// C の SecPdu_ParseStatus と同じ値
#[repr(u8)]
pub enum Status {
    Ignored = 0,
    BadLength = 1,
    Accepted = 2,
}

/// C の SecPdu_ParseResult と同じ並び
#[repr(C)]
pub struct Parsed {
    counter: u64,
    message_index: u8,
    status: Status,
}

fn parse(table: &[Entry], can_id: u32, data: &[u8]) -> Parsed {
    for (index, entry) in (0u8..).zip(table) {
        if entry.is_tx || entry.can_id != can_id {
            continue;
        }
        let expected = COUNTER_LENGTH + usize::from(entry.payload_length) + TAG_LENGTH;
        // 先頭の8バイトは「あるときだけ取れる」形なので、長さの確かめを忘れても範囲の外は読まない
        return match data.first_chunk::<COUNTER_LENGTH>() {
            Some(head) if data.len() == expected => Parsed {
                counter: u64::from_be_bytes(*head),
                message_index: index,
                status: Status::Accepted,
            },
            _ => Parsed { counter: 0, message_index: index, status: Status::BadLength },
        };
    }
    Parsed { counter: 0, message_index: 0, status: Status::Ignored }
}

/// C から呼ぶ入口。言語の守りを外す（unsafe）のは、この関数だけ。
///
/// # Safety
/// table は table_length 個、data は length バイト読めること。result は書けること。
#[no_mangle]
pub unsafe extern "C" fn Rust_Parse(
    table: *const Entry,
    table_length: u8,
    can_id: u32,
    data: *const u8,
    length: u8,
    result: *mut Parsed,
) {
    // SAFETY: 渡された番地と長さが正しいことは、呼ぶ側（C）が守る
    let (table, data) = unsafe {
        (
            core::slice::from_raw_parts(table, usize::from(table_length)),
            core::slice::from_raw_parts(data, usize::from(length)),
        )
    };
    let parsed = parse(table, can_id, data);
    // SAFETY: 同上
    unsafe { result.write(parsed) };
}

// C の標準の関数。引数がなく、いつ呼んでも安全なので safe と宣言する
unsafe extern "C" {
    safe fn abort() -> !;
}

#[panic_handler]
fn panic(_: &core::panic::PanicInfo) -> ! {
    abort()
}
