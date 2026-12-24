"""テスト全体の決まり。開発用のイメージの中だけで流すテストに、only_in_image の印を付ける。"""

from pathlib import Path

import pytest

# イメージの中にだけある場所。docker/Dockerfile と違うと、イメージの中でも飛ばしてしまう
ONLY_IN_IMAGE = "/opt/wolfssl"


def pytest_runtest_setup(item: pytest.Item) -> None:
    # イメージの中では飛ばさない。道具がなければ、落ちて気づける
    if item.get_closest_marker("only_in_image") and not Path(ONLY_IN_IMAGE).exists():
        pytest.skip("開発用のイメージの中だけで見る")
