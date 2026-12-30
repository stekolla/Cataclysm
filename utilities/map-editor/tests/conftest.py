"""Exercise LanceDB without downloading a model or touching the user's vector cache."""

import pytest

from server import discovery


class TestEncoder:
    def get_embedding_model(self):
        return self

    def compute_source_embeddings(self, texts):
        return [[1.0, 0.0] + [0.0] * 382 for _ in texts]

    def compute_query_embeddings(self, queries):
        # Orthogonal vectors leave lexical rankings deterministic in catalog fixtures.
        return [[0.0, 1.0] + [0.0] * 382 for _ in queries]


@pytest.fixture(autouse=True)
def local_search(tmp_path, monkeypatch):
    monkeypatch.setenv("XDG_CACHE_HOME", str(tmp_path / "cache"))
    monkeypatch.setattr(discovery, "_encoder", TestEncoder)
