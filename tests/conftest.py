"""テスト全体の決まり。開発用のイメージの中だけで流すテストに、only_in_image の印を付ける。"""

from pathlib import Path

import pytest

# 印を付けたテストは、イメージの中では飛ばさない。道具がなければ、落ちて気づける
IN_IMAGE = Path("/opt/wolfssl").exists()


def pytest_runtest_setup(item: pytest.Item) -> None:
    if item.get_closest_marker("only_in_image") and not IN_IMAGE:
        pytest.skip("開発用のイメージの中だけで見る")
