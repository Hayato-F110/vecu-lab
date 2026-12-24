# SEI CERT C Coding Standard（手元の写し）

C のコードを安全に書くための決まり。必須の決まり（Rules）122個と、推奨（Recommendations）183個の原文（英語）を置く。
コードを決まりと照らすときに、毎回ネットで読み直さずに確かめるため。**この写しがあることは、このリポジトリのコードが CERT C に準拠していることを意味しない**。

| フォルダ・ファイル | 中身 |
| --- | --- |
| [03.rules/](03.rules/) | 必須の決まり |
| [08.recommendations/](08.recommendations/) | 推奨 |
| [04.back-matter/](04.back-matter/) | 参考文献・用語・未定義の動作・未規定の動作（決まりの本文が引く付録） |
| [LICENSE](LICENSE) | 公式の利用条件の原文 |

## 出典と使用許諾

- 出典：[公式サイト](https://cmu-sei.github.io/secure-coding-standards/sei-cert-c-coding-standard/)の元のファイル（[GitHub の cmu-sei/secure-coding-standards](https://github.com/cmu-sei/secure-coding-standards/tree/053d20aeb88287143db7d26d8e96b5dc675e4de7/content/4.sei-cert-c-coding-standard)、コミット `053d20aeb882`、2026-12-24 に取得）
- © 2026 Carnegie Mellon University。Carnegie Mellon と CERT は、Carnegie Mellon University の登録商標
- 使用許諾：本文は [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)、コードの例は [MIT](https://opensource.org/license/mit)
- 写したファイルの中身は変えていない。入れていないもの：検査の道具ごとの対応表、ほかの規格との対応表、まえがき、管理用のページ。この README は、このプロジェクトで書いた

## 見るときの注意

- 公式は更新が続いている。決まりの判断に使うときは、公式の最新と違いがないかも見る
- 本文の中のリンク（`/sei-cert-c-coding-standard/…`）は公式サイト用なので、ここでは開けない。番号を下の一覧で引く。画像は、公式の元のファイルでも開けないものがある
- 優先度は、本文の「Risk Assessment」の表の値。L1 がいちばん高い。「—」は、本文に値がないもの

## 必須の決まり（122個）

| 番号 | 題名（原文） | 優先度 |
| --- | --- | --- |
| [ARR30-C](03.rules/03.arrays-arr/2.arr30-c.md) | Do not form or use out-of-bounds pointers or array subscripts | L2 |
| [ARR32-C](03.rules/03.arrays-arr/3.arr32-c.md) | Ensure size arguments for variable length arrays are in a valid range | L2 |
| [ARR36-C](03.rules/03.arrays-arr/4.arr36-c.md) | Do not subtract or compare two pointers that do not refer to the same array | L3 |
| [ARR37-C](03.rules/03.arrays-arr/5.arr37-c.md) | Do not add or subtract an integer to a pointer to a non-array object | L2 |
| [ARR38-C](03.rules/03.arrays-arr/6.arr38-c.md) | Guarantee that library functions do not form invalid pointers | L2 |
| [ARR39-C](03.rules/03.arrays-arr/7.arr39-c.md) | Do not add or subtract a scaled integer to a pointer | L2 |
| [STR30-C](03.rules/04.characters-and-strings-str/2.str30-c.md) | Do not attempt to modify string literals | L2 |
| [STR31-C](03.rules/04.characters-and-strings-str/3.str31-c.md) | Guarantee that storage for strings has sufficient space for character data and the null terminator | L2 |
| [STR32-C](03.rules/04.characters-and-strings-str/4.str32-c.md) | Do not pass a non-null-terminated character sequence to a library function that expects a string | L1 |
| [STR34-C](03.rules/04.characters-and-strings-str/5.str34-c.md) | Cast characters to unsigned char before converting to larger integer sizes | L2 |
| [STR37-C](03.rules/04.characters-and-strings-str/6.str37-c.md) | Arguments to character-handling functions must be representable as an unsigned char | L3 |
| [STR38-C](03.rules/04.characters-and-strings-str/7.str38-c.md) | Do not confuse narrow and wide character strings and functions | L1 |
| [CON30-C](03.rules/05.concurrency-con/02.con30-c.md) | Clean up thread-specific storage | L3 |
| [CON31-C](03.rules/05.concurrency-con/03.con31-c.md) | Do not destroy a mutex while it is locked | L3 |
| [CON32-C](03.rules/05.concurrency-con/04.con32-c.md) | Prevent data races when accessing bit-fields from multiple threads | L3 |
| [CON33-C](03.rules/05.concurrency-con/05.con33-c.md) | Avoid race conditions when using library functions | L3 |
| [CON34-C](03.rules/05.concurrency-con/06.con34-c.md) | Declare objects shared between threads with appropriate storage durations | L3 |
| [CON35-C](03.rules/05.concurrency-con/07.con35-c.md) | Avoid deadlock by locking in a predefined order | L3 |
| [CON36-C](03.rules/05.concurrency-con/08.con36-c.md) | Wrap functions that can spuriously wake up in a loop | L3 |
| [CON37-C](03.rules/05.concurrency-con/09.con37-c.md) | Do not call signal() in a multithreaded program | L3 |
| [CON38-C](03.rules/05.concurrency-con/10.con38-c.md) | Preserve thread safety and liveness when using condition variables | L3 |
| [CON39-C](03.rules/05.concurrency-con/11.con39-c.md) | Do not join or detach a thread that was previously joined or detached | L3 |
| [CON40-C](03.rules/05.concurrency-con/12.con40-c.md) | Do not refer to an atomic variable twice in an expression | L2 |
| [CON41-C](03.rules/05.concurrency-con/13.con41-c.md) | Wrap functions that can fail spuriously in a loop | L3 |
| [CON43-C](03.rules/05.concurrency-con/15.con43-c.md) | Do not allow data races in multithreaded code | L3 |
| [DCL30-C](03.rules/06.declarations-and-initialization-dcl/02.dcl30-c.md) | Declare objects with appropriate storage durations | L2 |
| [DCL31-C](03.rules/06.declarations-and-initialization-dcl/03.dcl31-c.md) | Declare identifiers before using them | L3 |
| [DCL36-C](03.rules/06.declarations-and-initialization-dcl/04.dcl36-c.md) | Do not declare an identifier with conflicting linkage classifications | L2 |
| [DCL37-C](03.rules/06.declarations-and-initialization-dcl/05.dcl37-c.md) | Do not declare or define a reserved identifier | L3 |
| [DCL38-C](03.rules/06.declarations-and-initialization-dcl/06.dcl38-c.md) | Use the correct syntax when declaring a flexible array member | L3 |
| [DCL39-C](03.rules/06.declarations-and-initialization-dcl/07.dcl39-c.md) | Avoid information leakage when passing a structure across a trust boundary | L3 |
| [DCL40-C](03.rules/06.declarations-and-initialization-dcl/08.dcl40-c.md) | Do not create incompatible declarations of the same function or object | L3 |
| [DCL41-C](03.rules/06.declarations-and-initialization-dcl/09.dcl41-c.md) | Do not declare variables inside a switch statement before the first case label | L2 |
| [DCL42-C](03.rules/06.declarations-and-initialization-dcl/10.dcl42-c.md) | Only call functions with the unsequenced or reproducible attributes if they actually have the asserted property | — |
| [ENV30-C](03.rules/07.environment-env/2.env30-c.md) | Do not modify the object referenced by the return value of certain functions | L3 |
| [ENV31-C](03.rules/07.environment-env/3.env31-c.md) | Do not rely on an environment pointer following an operation that may invalidate it | L3 |
| [ENV32-C](03.rules/07.environment-env/4.env32-c.md) | All exit handlers must return normally | L1 |
| [ENV33-C](03.rules/07.environment-env/5.env33-c.md) | Do not call system() | L1 |
| [ENV34-C](03.rules/07.environment-env/6.env34-c.md) | Do not store pointers returned by certain functions | L3 |
| [ERR30-C](03.rules/08.error-handling-err/2.err30-c.md) | Take care when reading errno | L1 |
| [ERR32-C](03.rules/08.error-handling-err/3.err32-c.md) | Do not rely on indeterminate values of errno | L3 |
| [ERR33-C](03.rules/08.error-handling-err/4.err33-c.md) | Detect and handle standard library errors | L1 |
| [ERR34-C](03.rules/08.error-handling-err/5.err34-c.md) | Detect errors when converting a string to a number | L2 |
| [EXP30-C](03.rules/09.expressions-exp/02.exp30-c.md) | Do not depend on the order of evaluation for side effects | L2 |
| [EXP32-C](03.rules/09.expressions-exp/03.exp32-c.md) | Do not access a volatile object through a nonvolatile reference | L2 |
| [EXP33-C](03.rules/09.expressions-exp/04.exp33-c.md) | Do not read uninitialized memory | L1 |
| [EXP34-C](03.rules/09.expressions-exp/05.exp34-c.md) | Do not dereference null pointers | L1 |
| [EXP35-C](03.rules/09.expressions-exp/06.exp35-c.md) | Do not modify objects with temporary lifetime | L2 |
| [EXP36-C](03.rules/09.expressions-exp/07.exp36-c.md) | Do not cast pointers into more strictly aligned pointer types | L3 |
| [EXP37-C](03.rules/09.expressions-exp/08.exp37-c.md) | Call functions with the correct number and type of arguments | L3 |
| [EXP39-C](03.rules/09.expressions-exp/09.exp39-c.md) | Do not access a variable through a pointer of an incompatible type | L3 |
| [EXP40-C](03.rules/09.expressions-exp/10.exp40-c.md) | Do not modify constant objects | L3 |
| [EXP42-C](03.rules/09.expressions-exp/11.exp42-c.md) | Do not compare padding data | L1 |
| [EXP43-C](03.rules/09.expressions-exp/12.exp43-c.md) | Avoid undefined behavior when using restrict-qualified pointers | L3 |
| [EXP44-C](03.rules/09.expressions-exp/13.exp44-c.md) | Do not rely on side effects in operands to sizeof, \_Alignof, or \_Generic | L3 |
| [EXP45-C](03.rules/09.expressions-exp/14.exp45-c.md) | Do not perform assignments in selection statements | L2 |
| [EXP46-C](03.rules/09.expressions-exp/15.exp46-c.md) | Do not use a bitwise operator with a Boolean-like operand | L2 |
| [EXP47-C](03.rules/09.expressions-exp/16.exp47-c.md) | Do not call va_arg with an argument of the incorrect type | L2 |
| [FLP30-C](03.rules/10.floating-point-flp/2.flp30-c.md) | Do not use floating-point variables as loop counters | L2 |
| [FLP32-C](03.rules/10.floating-point-flp/3.flp32-c.md) | Prevent or detect domain and range errors in math functions | L1 |
| [FLP34-C](03.rules/10.floating-point-flp/4.flp34-c.md) | Ensure that floating-point conversions are within range of the new type | L3 |
| [FLP36-C](03.rules/10.floating-point-flp/5.flp36-c.md) | Preserve precision when converting integral values to floating-point type | L3 |
| [FLP37-C](03.rules/10.floating-point-flp/6.flp37-c.md) | Do not use object representations to compare floating-point values | L3 |
| [FLP38-C](03.rules/10.floating-point-flp/7.flp38-c.md) | Avoid undefined behavior while using type-generic macro functions | L3 |
| [FIO30-C](03.rules/11.input-output-fio/02.fio30-c.md) | Exclude user input from format strings | L1 |
| [FIO32-C](03.rules/11.input-output-fio/03.fio32-c.md) | Do not perform operations on devices that are only appropriate for files | L3 |
| [FIO34-C](03.rules/11.input-output-fio/04.fio34-c.md) | Distinguish between characters read from a file and EOF or WEOF | L1 |
| [FIO37-C](03.rules/11.input-output-fio/05.fio37-c.md) | Do not assume that fgets() or fgetws() returns a nonempty string when successful | L1 |
| [FIO38-C](03.rules/11.input-output-fio/06.fio38-c.md) | Do not copy a FILE object | L3 |
| [FIO39-C](03.rules/11.input-output-fio/07.fio39-c.md) | Do not alternately input and output from a stream without an intervening flush or positioning call | L2 |
| [FIO40-C](03.rules/11.input-output-fio/08.fio40-c.md) | Reset strings on fgets() or fgetws() failure | L2 |
| [FIO41-C](03.rules/11.input-output-fio/09.fio41-c.md) | Do not call getc(), putc(), getwc(), or putwc() with a stream argument that has side effects | L3 |
| [FIO42-C](03.rules/11.input-output-fio/10.fio42-c.md) | Close files when they are no longer needed | L3 |
| [FIO44-C](03.rules/11.input-output-fio/11.fio44-c.md) | Only use values for fsetpos() that are returned from fgetpos() | L3 |
| [FIO45-C](03.rules/11.input-output-fio/12.fio45-c.md) | Avoid TOCTOU race conditions while accessing files | L2 |
| [FIO46-C](03.rules/11.input-output-fio/13.fio46-c.md) | Do not access a closed file | L3 |
| [FIO47-C](03.rules/11.input-output-fio/14.fio47-c.md) | Use valid format strings | L2 |
| [INT30-C](03.rules/12.integers-int/2.int30-c.md) | Ensure that unsigned integer operations do not wrap | L2 |
| [INT31-C](03.rules/12.integers-int/3.int31-c.md) | Ensure that integer conversions do not result in lost or misinterpreted data | L1 |
| [INT32-C](03.rules/12.integers-int/4.int32-c.md) | Ensure that operations on signed integers do not result in overflow | L1 |
| [INT33-C](03.rules/12.integers-int/5.int33-c.md) | Ensure that division and remainder operations do not result in divide-by-zero errors | L2 |
| [INT34-C](03.rules/12.integers-int/6.int34-c.md) | Do not shift an expression by a negative number of bits or by greater than or equal to the number of bits that exist in the operand | L3 |
| [INT35-C](03.rules/12.integers-int/7.int35-c.md) | Use correct integer precisions | L3 |
| [INT36-C](03.rules/12.integers-int/8.int36-c.md) | Converting a pointer to integer or integer to pointer | L3 |
| [MEM30-C](03.rules/13.memory-management-mem/2.mem30-c.md) | Do not access freed memory | L2 |
| [MEM31-C](03.rules/13.memory-management-mem/3.mem31-c.md) | Free dynamically allocated memory when no longer needed | L3 |
| [MEM33-C](03.rules/13.memory-management-mem/4.mem33-c.md) | Allocate and copy structures containing a flexible array member dynamically | L3 |
| [MEM34-C](03.rules/13.memory-management-mem/5.mem34-c.md) | Only free memory allocated dynamically | L2 |
| [MEM35-C](03.rules/13.memory-management-mem/6.mem35-c.md) | Allocate sufficient memory for an object | L2 |
| [MEM36-C](03.rules/13.memory-management-mem/7.mem36-c.md) | Do not modify the alignment of objects by calling realloc() | L3 |
| [WIN30-C](03.rules/14.microsoft-windows-win/2.win30-c.md) | Properly pair allocation and deallocation functions | L3 |
| [MSC30-C](03.rules/15.miscellaneous-msc/2.msc30-c.md) | Do not use the rand() function for generating pseudorandom numbers | L3 |
| [MSC32-C](03.rules/15.miscellaneous-msc/3.msc32-c.md) | Properly seed pseudorandom number generators | L1 |
| [MSC33-C](03.rules/15.miscellaneous-msc/4.msc33-c.md) | Do not pass invalid data to the asctime() function | L2 |
| [MSC37-C](03.rules/15.miscellaneous-msc/5.msc37-c.md) | Ensure that control never reaches the end of a non-void function | L2 |
| [MSC38-C](03.rules/15.miscellaneous-msc/6.msc38-c.md) | Do not treat a predefined identifier as an object if it might only be implemented as a macro | L3 |
| [MSC39-C](03.rules/15.miscellaneous-msc/7.msc39-c.md) | Do not call va_arg() on a va_list that has an indeterminate value | L3 |
| [MSC40-C](03.rules/15.miscellaneous-msc/8.msc40-c.md) | Do not violate constraints | L3 |
| [MSC41-C](03.rules/15.miscellaneous-msc/9.msc41-c.md) | Never hard code sensitive information | L2 |
| [POS30-C](03.rules/16.posix-pos/02.pos30-c.md) | Use the readlink() function properly | L1 |
| [POS34-C](03.rules/16.posix-pos/03.pos34-c.md) | Do not call putenv() with a pointer to an automatic variable as the argument | L2 |
| [POS35-C](03.rules/16.posix-pos/04.pos35-c.md) | Avoid race conditions while checking for the existence of a symbolic link | L2 |
| [POS36-C](03.rules/16.posix-pos/05.pos36-c.md) | Observe correct revocation order while relinquishing privileges | L1 |
| [POS37-C](03.rules/16.posix-pos/06.pos37-c.md) | Ensure that privilege relinquishment is successful | L1 |
| [POS38-C](03.rules/16.posix-pos/07.pos38-c.md) | Beware of race conditions when using fork and file descriptors | L3 |
| [POS39-C](03.rules/16.posix-pos/08.pos39-c.md) | Use the correct byte ordering when transferring data between systems | L1 |
| [POS44-C](03.rules/16.posix-pos/09.pos44-c.md) | Do not use signals to terminate threads | L3 |
| [POS47-C](03.rules/16.posix-pos/10.pos47-c.md) | Do not use threads that can be canceled asynchronously | L3 |
| [POS48-C](03.rules/16.posix-pos/11.pos48-c.md) | Do not unlock or destroy another POSIX thread's mutex | L3 |
| [POS49-C](03.rules/16.posix-pos/12.pos49-c.md) | When data must be accessed by multiple threads, provide a mutex and guarantee no adjacent data is also accessed | L3 |
| [POS50-C](03.rules/16.posix-pos/13.pos50-c.md) | Declare objects shared between POSIX threads with appropriate storage durations | L3 |
| [POS51-C](03.rules/16.posix-pos/14.pos51-c.md) | Avoid deadlock with POSIX threads by locking in predefined order | L3 |
| [POS52-C](03.rules/16.posix-pos/15.pos52-c.md) | Do not perform operations that can block while holding a POSIX lock | L3 |
| [POS53-C](03.rules/16.posix-pos/16.pos53-c.md) | Do not use more than one mutex for concurrent waiting operations on a condition variable | L2 |
| [POS54-C](03.rules/16.posix-pos/17.pos54-c.md) | Detect and handle POSIX library errors | L1 |
| [PRE30-C](03.rules/17.preprocessor-pre/2.pre30-c.md) | Do not create a universal character name through concatenation | L3 |
| [PRE31-C](03.rules/17.preprocessor-pre/3.pre31-c.md) | Avoid side effects in arguments to unsafe macros | L3 |
| [PRE32-C](03.rules/17.preprocessor-pre/4.pre32-c.md) | Do not use preprocessor directives in invocations of function-like macros | L3 |
| [SIG30-C](03.rules/18.signals-sig/2.sig30-c.md) | Call only asynchronous-safe functions within signal handlers | L1 |
| [SIG31-C](03.rules/18.signals-sig/3.sig31-c.md) | Do not access shared objects in signal handlers | L1 |
| [SIG34-C](03.rules/18.signals-sig/4.sig34-c.md) | Do not call signal() from within interruptible signal handlers | L3 |
| [SIG35-C](03.rules/18.signals-sig/5.sig35-c.md) | Do not return from a computational exception signal handler | L3 |

## 推奨（183個）

| 番号 | 題名（原文） | 優先度 |
| --- | --- | --- |
| [API00-C](08.recommendations/02.application-programming-interfaces-api/02.api00-c.md) | Functions should validate their parameters | L3 |
| [API01-C](08.recommendations/02.application-programming-interfaces-api/03.api01-c.md) | Avoid laying out strings in memory directly before sensitive data | L1 |
| [API02-C](08.recommendations/02.application-programming-interfaces-api/04.api02-c.md) | Functions that read or write to or from an array should take an argument to specify the source or target size | L1 |
| [API03-C](08.recommendations/02.application-programming-interfaces-api/05.api03-c.md) | Create consistent interfaces and capabilities across related functions | L3 |
| [API04-C](08.recommendations/02.application-programming-interfaces-api/06.api04-c.md) | Provide a consistent and usable error-checking mechanism | L3 |
| [API05-C](08.recommendations/02.application-programming-interfaces-api/07.api05-c.md) | Use conformant array parameters | L1 |
| [API07-C](08.recommendations/02.application-programming-interfaces-api/08.api07-c.md) | Enforce type safety | L3 |
| [API09-C](08.recommendations/02.application-programming-interfaces-api/09.api09-c.md) | Compatible values should have the same type | L3 |
| [API10-C](08.recommendations/02.application-programming-interfaces-api/10.api10-c.md) | APIs should have security options enabled by default | L3 |
| [ARR00-C](08.recommendations/03.arrays-arr/2.arr00-c.md) | Understand how arrays work | L2 |
| [ARR01-C](08.recommendations/03.arrays-arr/3.arr01-c.md) | Do not apply the sizeof operator to a pointer when taking the size of an array | L1 |
| [ARR02-C](08.recommendations/03.arrays-arr/4.arr02-c.md) | Explicitly specify array bounds, even if implicitly defined by an initializer | L2 |
| [STR00-C](08.recommendations/04.characters-and-strings-str/02.str00-c.md) | Represent characters using an appropriate type | L3 |
| [STR01-C](08.recommendations/04.characters-and-strings-str/03.str01-c.md) | Adopt and implement a consistent plan for managing strings | L3 |
| [STR02-C](08.recommendations/04.characters-and-strings-str/04.str02-c.md) | Sanitize data passed to complex subsystems | L2 |
| [STR03-C](08.recommendations/04.characters-and-strings-str/05.str03-c.md) | Do not inadvertently truncate a string | L3 |
| [STR04-C](08.recommendations/04.characters-and-strings-str/06.str04-c.md) | Use plain char for characters in the basic character set | L3 |
| [STR05-C](08.recommendations/04.characters-and-strings-str/07.str05-c.md) | Use pointers to const when referring to string literals | L3 |
| [STR06-C](08.recommendations/04.characters-and-strings-str/08.str06-c.md) | Do not assume that strtok() leaves the parse string unchanged | L2 |
| [STR09-C](08.recommendations/04.characters-and-strings-str/09.str09-c.md) | Don't assume numeric values for expressions with type plain character | L3 |
| [STR10-C](08.recommendations/04.characters-and-strings-str/10.str10-c.md) | Do not concatenate different type of string literals | L3 |
| [STR11-C](08.recommendations/04.characters-and-strings-str/11.str11-c.md) | Do not specify the bound of a character array initialized with a string literal | L2 |
| [CON01-C](08.recommendations/05.concurrency-con/02.con01-c.md) | Acquire and release synchronization primitives in the same module, at the same level of abstraction | L3 |
| [CON02-C](08.recommendations/05.concurrency-con/03.con02-c.md) | Do not use volatile as a synchronization primitive | L3 |
| [CON03-C](08.recommendations/05.concurrency-con/04.con03-c.md) | Ensure visibility when accessing shared variables | L3 |
| [CON04-C](08.recommendations/05.concurrency-con/05.con04-c.md) | Join or detach threads even if their exit status is unimportant | L3 |
| [CON05-C](08.recommendations/05.concurrency-con/06.con05-c.md) | Do not perform operations that can block while holding a lock | L3 |
| [CON06-C](08.recommendations/05.concurrency-con/07.con06-c.md) | Ensure that every mutex outlives the data it protects | L3 |
| [CON07-C](08.recommendations/05.concurrency-con/08.con07-c.md) | Ensure that compound operations on shared variables are atomic | L2 |
| [CON08-C](08.recommendations/05.concurrency-con/09.con08-c.md) | Do not assume that a group of calls to independently atomic methods is atomic | L3 |
| [CON09-C](08.recommendations/05.concurrency-con/10.con09-c.md) | Avoid the ABA problem when using lock-free algorithms | L3 |
| [DCL00-C](08.recommendations/06.declarations-and-initialization-dcl/02.dcl00-c.md) | Const-qualify immutable objects | L3 |
| [DCL01-C](08.recommendations/06.declarations-and-initialization-dcl/03.dcl01-c.md) | Do not reuse variable names in subscopes | L3 |
| [DCL02-C](08.recommendations/06.declarations-and-initialization-dcl/04.dcl02-c.md) | Use visually distinct identifiers | L3 |
| [DCL03-C](08.recommendations/06.declarations-and-initialization-dcl/05.dcl03-c.md) | Use a static assertion to test the value of a constant expression | L3 |
| [DCL04-C](08.recommendations/06.declarations-and-initialization-dcl/06.dcl04-c.md) | Do not declare more than one variable per declaration | L3 |
| [DCL05-C](08.recommendations/06.declarations-and-initialization-dcl/07.dcl05-c.md) | Use typedefs of non-pointer types only | L3 |
| [DCL06-C](08.recommendations/06.declarations-and-initialization-dcl/08.dcl06-c.md) | Use meaningful symbolic constants to represent literal values | L3 |
| [DCL07-C](08.recommendations/06.declarations-and-initialization-dcl/09.dcl07-c.md) | Include the appropriate type information in function declarators | L3 |
| [DCL08-C](08.recommendations/06.declarations-and-initialization-dcl/10.dcl08-c.md) | Properly encode relationships in constant definitions | L3 |
| [DCL09-C](08.recommendations/06.declarations-and-initialization-dcl/11.dcl09-c.md) | Declare functions that return errno with a return type of errno_t | L3 |
| [DCL10-C](08.recommendations/06.declarations-and-initialization-dcl/12.dcl10-c.md) | Maintain the contract between the writer and caller of variadic functions | L2 |
| [DCL11-C](08.recommendations/06.declarations-and-initialization-dcl/13.dcl11-c.md) | Understand the type issues associated with variadic functions | L1 |
| [DCL12-C](08.recommendations/06.declarations-and-initialization-dcl/14.dcl12-c.md) | Implement abstract data types using opaque types | L3 |
| [DCL13-C](08.recommendations/06.declarations-and-initialization-dcl/15.dcl13-c.md) | Declare function parameters that are pointers to values not changed by the function as const | L3 |
| [DCL15-C](08.recommendations/06.declarations-and-initialization-dcl/16.dcl15-c.md) | Declare file-scope objects or functions that do not need external linkage as static | L3 |
| [DCL16-C](08.recommendations/06.declarations-and-initialization-dcl/17.dcl16-c.md) | Use "L," not "l," to indicate a long value | L3 |
| [DCL17-C](08.recommendations/06.declarations-and-initialization-dcl/18.dcl17-c.md) | Beware of miscompiled volatile-qualified variables | L3 |
| [DCL18-C](08.recommendations/06.declarations-and-initialization-dcl/19.dcl18-c.md) | Do not begin integer constants with 0 when specifying a decimal value | L3 |
| [DCL19-C](08.recommendations/06.declarations-and-initialization-dcl/20.dcl19-c.md) | Minimize the scope of variables and functions | L3 |
| [DCL20-C](08.recommendations/06.declarations-and-initialization-dcl/21.dcl20-c.md) | Explicitly specify void when a function accepts no arguments | L1 |
| [DCL21-C](08.recommendations/06.declarations-and-initialization-dcl/22.dcl21-c.md) | Understand the storage of compound literals | L3 |
| [DCL22-C](08.recommendations/06.declarations-and-initialization-dcl/23.dcl22-c.md) | Use volatile for data that cannot be cached | L3 |
| [DCL23-C](08.recommendations/06.declarations-and-initialization-dcl/24.dcl23-c.md) | Guarantee that mutually visible identifiers are unique | L2 |
| [ENV01-C](08.recommendations/07.environment-env/2.env01-c.md) | Do not make assumptions about the size of an environment variable | L2 |
| [ENV02-C](08.recommendations/07.environment-env/3.env02-c.md) | Beware of multiple environment variables with the same effective name | L3 |
| [ENV03-C](08.recommendations/07.environment-env/4.env03-c.md) | Sanitize the environment when invoking external programs | L2 |
| [ENV04-C](08.recommendations/07.environment-env/5.env04-c.md) | Protect programs whose behavior can be controlled by environment variables | — |
| [ERR00-C](08.recommendations/08.error-handling-err/2.err00-c.md) | Adopt and implement a consistent and comprehensive error-handling policy | L3 |
| [ERR01-C](08.recommendations/08.error-handling-err/3.err01-c.md) | Use ferror() rather than errno to check for FILE stream errors | L2 |
| [ERR02-C](08.recommendations/08.error-handling-err/4.err02-c.md) | Avoid in-band error indicators | L3 |
| [ERR04-C](08.recommendations/08.error-handling-err/5.err04-c.md) | Choose an appropriate termination strategy | L3 |
| [ERR05-C](08.recommendations/08.error-handling-err/6.err05-c.md) | Application-independent code should provide error detection without dictating error handling | L2 |
| [ERR06-C](08.recommendations/08.error-handling-err/7.err06-c.md) | Understand the termination behavior of assert() and abort() | L3 |
| [ERR07-C](08.recommendations/08.error-handling-err/8.err07-c.md) | Prefer functions that support error checking over equivalent functions that don't | L1 |
| [EXP00-C](08.recommendations/09.expressions-exp/02.exp00-c.md) | Use parentheses for precedence of operation | L2 |
| [EXP02-C](08.recommendations/09.expressions-exp/03.exp02-c.md) | Be aware of the short-circuit behavior of the logical AND and OR operators | L3 |
| [EXP03-C](08.recommendations/09.expressions-exp/04.exp03-c.md) | Do not assume the size of a structure is the sum of the sizes of its members | L3 |
| [EXP05-C](08.recommendations/09.expressions-exp/05.exp05-c.md) | Do not cast away a const qualification | L3 |
| [EXP07-C](08.recommendations/09.expressions-exp/06.exp07-c.md) | Do not diminish the benefits of constants by assuming their values in expressions | L3 |
| [EXP08-C](08.recommendations/09.expressions-exp/07.exp08-c.md) | Ensure pointer arithmetic is used correctly | L2 |
| [EXP09-C](08.recommendations/09.expressions-exp/08.exp09-c.md) | Use sizeof to determine the size of a type or variable | L2 |
| [EXP10-C](08.recommendations/09.expressions-exp/09.exp10-c.md) | Do not depend on the order of evaluation of subexpressions or the order in which side effects take place | L2 |
| [EXP11-C](08.recommendations/09.expressions-exp/10.exp11-c.md) | Do not make assumptions regarding the layout of structures with bit-fields | L3 |
| [EXP12-C](08.recommendations/09.expressions-exp/11.exp12-c.md) | Do not ignore values returned by functions | L3 |
| [EXP13-C](08.recommendations/09.expressions-exp/12.exp13-c.md) | Treat relational and equality operators as if they were nonassociative | L3 |
| [EXP14-C](08.recommendations/09.expressions-exp/13.exp14-c.md) | Beware of integer promotion when performing bitwise operations on integer types smaller than int | L3 |
| [EXP15-C](08.recommendations/09.expressions-exp/14.exp15-c.md) | Do not place a semicolon on the same line as an if, for, or while statement | L1 |
| [EXP16-C](08.recommendations/09.expressions-exp/15.exp16-c.md) | Do not compare function pointers to constant values | L2 |
| [EXP19-C](08.recommendations/09.expressions-exp/16.exp19-c.md) | Use braces for the body of an if, for, or while statement | L1 |
| [EXP20-C](08.recommendations/09.expressions-exp/17.exp20-c.md) | Perform explicit tests to determine success, true and false, and equality | L1 |
| [FLP00-C](08.recommendations/10.floating-point-flp/2.flp00-c.md) | Understand the limitations of floating-point numbers | L3 |
| [FLP01-C](08.recommendations/10.floating-point-flp/3.flp01-c.md) | Take care in rearranging floating-point expressions | L3 |
| [FLP02-C](08.recommendations/10.floating-point-flp/4.flp02-c.md) | Avoid using floating-point numbers when precise computation is needed | L3 |
| [FLP03-C](08.recommendations/10.floating-point-flp/5.flp03-c.md) | Detect and handle floating-point errors | L3 |
| [FLP04-C](08.recommendations/10.floating-point-flp/6.flp04-c.md) | Check floating-point inputs for exceptional values | L3 |
| [FLP05-C](08.recommendations/10.floating-point-flp/7.flp05-c.md) | Do not use denormalized numbers | L3 |
| [FLP06-C](08.recommendations/10.floating-point-flp/8.flp06-c.md) | Convert integers to floating point for floating-point operations | L3 |
| [FLP07-C](08.recommendations/10.floating-point-flp/9.flp07-c.md) | Cast the return value of a function that returns a floating-point type | L3 |
| [FIO01-C](08.recommendations/11.input-output-fio/02.fio01-c.md) | Be careful using functions that use file names for identification | L1 |
| [FIO02-C](08.recommendations/11.input-output-fio/03.fio02-c.md) | Canonicalize path names originating from tainted sources | L3 |
| [FIO03-C](08.recommendations/11.input-output-fio/04.fio03-c.md) | Do not make assumptions about fopen() and file creation | L3 |
| [FIO05-C](08.recommendations/11.input-output-fio/05.fio05-c.md) | Identify files using multiple file attributes | L3 |
| [FIO06-C](08.recommendations/11.input-output-fio/06.fio06-c.md) | Create files with appropriate access permissions | L3 |
| [FIO08-C](08.recommendations/11.input-output-fio/07.fio08-c.md) | Take care when calling remove() on an open file | L3 |
| [FIO09-C](08.recommendations/11.input-output-fio/08.fio09-c.md) | Be careful with binary data when transferring data across systems | L3 |
| [FIO10-C](08.recommendations/11.input-output-fio/09.fio10-c.md) | Take care when using the rename() function | L3 |
| [FIO11-C](08.recommendations/11.input-output-fio/10.fio11-c.md) | Take care when specifying the mode parameter of fopen() | L3 |
| [FIO13-C](08.recommendations/11.input-output-fio/11.fio13-c.md) | Never push back anything other than one read character | L3 |
| [FIO14-C](08.recommendations/11.input-output-fio/12.fio14-c.md) | Understand the difference between text mode and binary mode with file streams | L3 |
| [FIO15-C](08.recommendations/11.input-output-fio/13.fio15-c.md) | Ensure that file operations are performed in a secure directory | L3 |
| [FIO17-C](08.recommendations/11.input-output-fio/14.fio17-c.md) | Do not rely on an ending null character when using fread() | L2 |
| [FIO18-C](08.recommendations/11.input-output-fio/15.fio18-c.md) | Never expect fwrite() to terminate the writing process at a null character | L3 |
| [FIO19-C](08.recommendations/11.input-output-fio/16.fio19-c.md) | Do not use fseek() and ftell() to compute the size of a regular file | L3 |
| [FIO20-C](08.recommendations/11.input-output-fio/17.fio20-c.md) | Avoid unintentional truncation when using fgets() or fgetws() | L1 |
| [FIO21-C](08.recommendations/11.input-output-fio/18.fio21-c.md) | Do not create temporary files in shared directories | L3 |
| [FIO22-C](08.recommendations/11.input-output-fio/19.fio22-c.md) | Close files before spawning processes | L3 |
| [FIO23-C](08.recommendations/11.input-output-fio/20.fio23-c.md) | Do not exit with unflushed data in stdout or stderr | L3 |
| [FIO24-C](08.recommendations/11.input-output-fio/21.fio24-c.md) | Do not open a file that is already open | L3 |
| [INT00-C](08.recommendations/12.integers-int/02.int00-c.md) | Understand the data model used by your implementation(s) | L3 |
| [INT01-C](08.recommendations/12.integers-int/03.int01-c.md) | Use size_t for all integer values representing the size of an object | L2 |
| [INT02-C](08.recommendations/12.integers-int/04.int02-c.md) | Understand integer conversion rules | L3 |
| [INT04-C](08.recommendations/12.integers-int/05.int04-c.md) | Enforce limits on integer values originating from tainted sources | L1 |
| [INT05-C](08.recommendations/12.integers-int/06.int05-c.md) | Do not use input functions to convert character data if they cannot handle all possible inputs | L2 |
| [INT07-C](08.recommendations/12.integers-int/07.int07-c.md) | Use only explicitly signed or unsigned char type for numeric values | L1 |
| [INT08-C](08.recommendations/12.integers-int/08.int08-c.md) | Verify that all integer values are in range | L3 |
| [INT09-C](08.recommendations/12.integers-int/09.int09-c.md) | Ensure enumeration constants map to unique values | L3 |
| [INT10-C](08.recommendations/12.integers-int/10.int10-c.md) | Do not assume a positive remainder when using the % operator | L3 |
| [INT12-C](08.recommendations/12.integers-int/11.int12-c.md) | Do not make assumptions about the type of a plain int bit-field when used in an expression | L3 |
| [INT13-C](08.recommendations/12.integers-int/12.int13-c.md) | Use bitwise operators only on unsigned operands | L2 |
| [INT14-C](08.recommendations/12.integers-int/13.int14-c.md) | Avoid performing bitwise and arithmetic operations on the same data | L3 |
| [INT15-C](08.recommendations/12.integers-int/14.int15-c.md) | Use intmax_t or uintmax_t for formatted IO on programmer-defined integer types | L2 |
| [INT16-C](08.recommendations/12.integers-int/15.int16-c.md) | Do not make assumptions about representation of signed integers | L3 |
| [INT17-C](08.recommendations/12.integers-int/16.int17-c.md) | Define integer constants in an implementation-independent manner | L3 |
| [INT18-C](08.recommendations/12.integers-int/17.int18-c.md) | Evaluate integer expressions in a larger size before comparing or assigning to that size | L1 |
| [MEM00-C](08.recommendations/13.memory-management-mem/02.mem00-c.md) | Allocate and free memory in the same module, at the same level of abstraction | L1 |
| [MEM01-C](08.recommendations/13.memory-management-mem/03.mem01-c.md) | Store a new value in pointers immediately after free() | L2 |
| [MEM02-C](08.recommendations/13.memory-management-mem/04.mem02-c.md) | Immediately cast the result of a memory allocation function call into a pointer to the allocated type | L3 |
| [MEM03-C](08.recommendations/13.memory-management-mem/05.mem03-c.md) | Clear sensitive information stored in reusable resources | L3 |
| [MEM04-C](08.recommendations/13.memory-management-mem/06.mem04-c.md) | Beware of zero-length allocations | L2 |
| [MEM05-C](08.recommendations/13.memory-management-mem/07.mem05-c.md) | Avoid large stack allocations | L2 |
| [MEM06-C](08.recommendations/13.memory-management-mem/08.mem06-c.md) | Ensure that sensitive data is not written out to disk | L3 |
| [MEM07-C](08.recommendations/13.memory-management-mem/09.mem07-c.md) | Ensure that the arguments to calloc(), when multiplied, do not wrap | L2 |
| [MEM10-C](08.recommendations/13.memory-management-mem/10.mem10-c.md) | Define and use a pointer validation function | L3 |
| [MEM11-C](08.recommendations/13.memory-management-mem/11.mem11-c.md) | Do not assume infinite heap space | L3 |
| [MEM12-C](08.recommendations/13.memory-management-mem/12.mem12-c.md) | Consider using a goto chain when leaving a function on error when using and releasing resources | L3 |
| [WIN00-C](08.recommendations/14.microsoft-windows-win/2.win00-c.md) | Be specific when dynamically loading libraries | L2 |
| [WIN01-C](08.recommendations/14.microsoft-windows-win/3.win01-c.md) | Do not forcibly terminate execution | L1 |
| [WIN02-C](08.recommendations/14.microsoft-windows-win/4.win02-c.md) | Restrict privileges when spawning child processes | L1 |
| [WIN03-C](08.recommendations/14.microsoft-windows-win/5.win03-c.md) | Understand HANDLE inheritance | L3 |
| [WIN04-C](08.recommendations/14.microsoft-windows-win/6.win04-c.md) | Consider encrypting function pointers | L3 |
| [MSC00-C](08.recommendations/15.miscellaneous-msc/02.msc00-c.md) | Compile cleanly at high warning levels | L3 |
| [MSC01-C](08.recommendations/15.miscellaneous-msc/03.msc01-c.md) | Strive for logical completeness | L3 |
| [MSC04-C](08.recommendations/15.miscellaneous-msc/04.msc04-c.md) | Use comments consistently and in a readable fashion | L3 |
| [MSC05-C](08.recommendations/15.miscellaneous-msc/05.msc05-c.md) | Do not manipulate time_t typed values directly | L3 |
| [MSC06-C](08.recommendations/15.miscellaneous-msc/06.msc06-c.md) | Beware of compiler optimizations | L1 |
| [MSC07-C](08.recommendations/15.miscellaneous-msc/07.msc07-c.md) | Detect and remove dead code | L3 |
| [MSC10-C](08.recommendations/15.miscellaneous-msc/08.msc10-c.md) | Character encoding: UTF8-related issues | L3 |
| [MSC11-C](08.recommendations/15.miscellaneous-msc/09.msc11-c.md) | Incorporate diagnostic tests using assertions | L3 |
| [MSC12-C](08.recommendations/15.miscellaneous-msc/10.msc12-c.md) | Detect and remove code that has no effect or is never executed | L3 |
| [MSC13-C](08.recommendations/15.miscellaneous-msc/11.msc13-c.md) | Detect and remove unused values | L3 |
| [MSC14-C](08.recommendations/15.miscellaneous-msc/12.msc14-c.md) | Do not introduce unnecessary platform dependencies | L3 |
| [MSC15-C](08.recommendations/15.miscellaneous-msc/13.msc15-c.md) | Do not depend on undefined behavior | L2 |
| [MSC17-C](08.recommendations/15.miscellaneous-msc/14.msc17-c.md) | Finish every set of statements associated with a case label with a break statement | L1 |
| [MSC18-C](08.recommendations/15.miscellaneous-msc/15.msc18-c.md) | Be careful while handling sensitive data, such as passwords, in program code | L3 |
| [MSC19-C](08.recommendations/15.miscellaneous-msc/16.msc19-c.md) | For functions that return an array, prefer returning an empty array over a null value | L3 |
| [MSC20-C](08.recommendations/15.miscellaneous-msc/17.msc20-c.md) | Do not use a switch statement to transfer control into a complex block | L2 |
| [MSC21-C](08.recommendations/15.miscellaneous-msc/18.msc21-c.md) | Use robust loop termination conditions | L3 |
| [MSC22-C](08.recommendations/15.miscellaneous-msc/19.msc22-c.md) | Use the setjmp(), longjmp() facility securely | L3 |
| [MSC23-C](08.recommendations/15.miscellaneous-msc/20.msc23-c.md) | Beware of vendor-specific library and language differences | L3 |
| [MSC24-C](08.recommendations/15.miscellaneous-msc/21.msc24-c.md) | Do not use deprecated or obsolescent functions | L1 |
| [MSC25-C](08.recommendations/15.miscellaneous-msc/22.msc25-c.md) | Do not use insecure or weak cryptographic algorithms | L3 |
| [MSC09-C](08.recommendations/15.miscellaneous-msc/23.msc09-c.md) | Character encoding: Use subset of ASCII for safety | L3 |
| [POS01-C](08.recommendations/16.posix-pos/2.pos01-c.md) | Check for the existence of links when dealing with files | L2 |
| [POS02-C](08.recommendations/16.posix-pos/3.pos02-c.md) | Follow the principle of least privilege | L2 |
| [POS04-C](08.recommendations/16.posix-pos/4.pos04-c.md) | Avoid using PTHREAD_MUTEX_NORMAL type mutex locks | L3 |
| [POS05-C](08.recommendations/16.posix-pos/5.pos05-c.md) | Limit access to files by creating a jail | L3 |
| [PRE00-C](08.recommendations/17.preprocessor-pre/02.pre00-c.md) | Prefer inline or static functions to function-like macros | L3 |
| [PRE01-C](08.recommendations/17.preprocessor-pre/03.pre01-c.md) | Use parentheses within macros around parameter names | L1 |
| [PRE02-C](08.recommendations/17.preprocessor-pre/04.pre02-c.md) | Macro replacement lists should be parenthesized | L1 |
| [PRE04-C](08.recommendations/17.preprocessor-pre/05.pre04-c.md) | Do not reuse a standard header file name | L3 |
| [PRE05-C](08.recommendations/17.preprocessor-pre/06.pre05-c.md) | Understand macro replacement when concatenating tokens or performing stringification | L3 |
| [PRE06-C](08.recommendations/17.preprocessor-pre/07.pre06-c.md) | Enclose header files in an include guard | L3 |
| [PRE07-C](08.recommendations/17.preprocessor-pre/08.pre07-c.md) | Avoid using repeated question marks | L3 |
| [PRE08-C](08.recommendations/17.preprocessor-pre/09.pre08-c.md) | Guarantee that header file names are unique | L3 |
| [PRE09-C](08.recommendations/17.preprocessor-pre/10.pre09-c.md) | Do not replace secure functions with deprecated or obsolescent functions | L1 |
| [PRE10-C](08.recommendations/17.preprocessor-pre/11.pre10-c.md) | Wrap multistatement macros in a do-while loop | L1 |
| [PRE11-C](08.recommendations/17.preprocessor-pre/12.pre11-c.md) | Do not conclude macro definitions with a semicolon | L2 |
| [PRE12-C](08.recommendations/17.preprocessor-pre/13.pre12-c.md) | Do not define unsafe macros | L3 |
| [PRE13-C](08.recommendations/17.preprocessor-pre/14.pre13-c.md) | Use the Standard predefined macros to test for versions and features. | L3 |
| [SIG00-C](08.recommendations/18.signals-sig/2.sig00-c.md) | Mask signals handled by noninterruptible signal handlers | L2 |
| [SIG01-C](08.recommendations/18.signals-sig/3.sig01-c.md) | Understand implementation-specific details regarding signal handler persistence | L3 |
| [SIG02-C](08.recommendations/18.signals-sig/4.sig02-c.md) | Avoid using signals to implement normal functionality | L2 |
