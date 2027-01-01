/* Linux の関数の、結果の値と引数の値に付けた名前。bsw/platform の中だけが使う */
#ifndef POSIX_H
#define POSIX_H

#define POSIX_OK (0)      /* 成功。0 を返す関数だけに使う */
#define POSIX_FAILED (-1) /* 失敗。番号や長さの代わりに返る */
#define NO_BYTES (0)      /* 読み書きした長さが 0 */
#define FIRST_FILE (0)    /* ファイルの番号で、いちばん小さいもの。これより小さければ、開けていない */

#endif
