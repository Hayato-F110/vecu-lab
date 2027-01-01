#!/bin/sh
# MISRA C の検査。1つの ECU の設定で、手書きの C と生成した C の全部を見る（docs/standard/03-coding.md「適用の範囲」）。
# 使い方：sh tools/misra.sh <ecu_a か ecu_b> <生成した C のフォルダ>
#
# --library=posix と -D：道具が Linux の関数と定数を知らないと、使った所の中を読めず、違反を見落とす。
#   読めない所は misra-config として知らせるので、この検査が落ちる
ecu=$1
generated=$2
exec cppcheck --std=c11 -q --check-level=exhaustive --error-exitcode=1 --inline-suppr --addon=misra --enable=style \
  --suppressions-list=config/misra-suppressions.txt --library=posix -D_GNU_SOURCE -D__linux__ -DIFNAMSIZ=16 -DENOENT=2 -DEINTR=4 -DEAGAIN=11 -DENODEV=19 -DCANFD_MAX_DLEN=64 -DCANFD_MTU=72U -DEWOULDBLOCK=11 -DSTDIN_FILENO=0 -DSTDOUT_FILENO=1 -DSTDERR_FILENO=2 \
  -I bsw/include -I bsw/os -I bsw/platform -I "$generated/$ecu" \
  bsw/secpdu bsw/challenge bsw/keym bsw/bswm bsw/csm bsw/crypto bsw/os bsw/platform "$ecu" "$generated/$ecu"
