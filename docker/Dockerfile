# 手元と CI で同じ道具を使うための、開発用のイメージ。配らない（wolfSSL が GPLv3 のため）。
# 版はすべて固定する。上げるときは、公式の変更履歴とセキュリティ情報を確かめてから直す。
FROM ghcr.io/astral-sh/uv:0.14.0@sha256:63f073253f2826c7776cfd6072c08003422c4ada0ed87c7edc734ad2358f2c7f AS uv

FROM debian:trixie-slim@sha256:faa19aad47c2bab02ff384beff2e98af8a452d6a089015a639b502e123d48979 AS base
RUN apt-get update \
 && apt-get install -y --no-install-recommends \
      autoconf automake libtool ca-certificates git \
      gcc libc6-dev make ninja-build cmake cppcheck \
      iproute2 python3 \
 && rm -rf /var/lib/apt/lists/*

# wolfSSL：暗号の計算（wolfCrypt）だけを使う。TLS は入れない。コミットの番号で固定する
FROM base AS wolfssl
RUN git clone --depth 1 --branch v5.9.6-stable https://github.com/wolfSSL/wolfssl.git /src/wolfssl \
 && test "$(git -C /src/wolfssl rev-parse HEAD)" = e45c9bb894c69176b7c1b8c45aa04fbe258a3370 \
 && cd /src/wolfssl && ./autogen.sh \
 && ./configure --prefix=/opt/wolfssl --enable-cryptonly --enable-static --disable-shared \
      --disable-examples --disable-crypttests \
 && make -j"$(nproc)" && make install
# Unity：C の単体テストの道具
FROM base AS unity
RUN git clone --depth 1 --branch v2.7.0 https://github.com/ThrowTheSwitch/Unity.git /src/unity \
 && test "$(git -C /src/unity rev-parse HEAD)" = b6763fbd9cedfacaa89e2ad9fd00d615a234e355 \
 && mkdir -p /opt/unity && cp /src/unity/src/*.c /src/unity/src/*.h /opt/unity/

# FreeRTOS：OS の層を差し替えて比べるために使う（MIT ライセンス。LICENSE.md も残す）。使う部分だけを写す
FROM base AS freertos
RUN git clone --depth 1 --branch V11.3.4 https://github.com/FreeRTOS/FreeRTOS-Kernel.git /src/freertos \
 && test "$(git -C /src/freertos rev-parse HEAD)" = 42f31723b1badb1cf23dbf05934d3d0d8ad65435 \
 && mkdir -p /opt/freertos/portable/ThirdParty/GCC \
 && cp -r /src/freertos/LICENSE.md /src/freertos/include /src/freertos/tasks.c /src/freertos/list.c \
      /src/freertos/queue.c /opt/freertos/ \
 && cp -r /src/freertos/portable/ThirdParty/GCC/Posix /opt/freertos/portable/ThirdParty/GCC/

FROM base AS dev
# rustc：受信の解析を C と比べる試験だけが使う。言語の版だけ固定し、Debian の修正版は受け入れる（古い修正版は配布元から消えるため）
# clang-tidy：製品の C の、誤りやすい書き方を見つける（tools/static.sh）
# clang：ファジング（tools/fuzz.sh）と、C の決まりの検査（tools/c_rules.py）と、生成器のテストが使う。ECU のビルドは gcc のまま。libclang-rt に libFuzzer と ASan・UBSan が入っている
RUN apt-get update \
 && apt-get install -y --no-install-recommends clang-19 libclang-rt-19-dev clang-tidy-19 'rustc=1.85.1+*' \
 && rm -rf /var/lib/apt/lists/*
COPY --from=uv /uv /usr/local/bin/uv
COPY --from=wolfssl /opt/wolfssl /opt/wolfssl
COPY --from=unity /opt/unity /opt/unity
COPY --from=freertos /opt/freertos /opt/freertos
# Python の仮想環境は、手元の .venv（Windows 用）と分けてイメージの中に置く
ENV UV_PROJECT_ENVIRONMENT=/opt/venv UV_LINK_MODE=copy UV_PYTHON=/usr/bin/python3 UV_PYTHON_DOWNLOADS=never
ENV PATH=/opt/venv/bin:$PATH
WORKDIR /work
COPY pyproject.toml uv.lock ./
RUN uv sync --frozen --no-install-project
