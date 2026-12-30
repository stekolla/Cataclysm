"""Lazy, disposable search index for a single repository snapshot."""

import hashlib
import json
import os
import re
from functools import lru_cache
from pathlib import Path

from .repository import display_text
from location_design import group_references, names

MODEL = "BAAI/bge-small-en-v1.5"
REVISION = "5c38ec7c405ec4b44b94cc5a9bb96e735b38267a"
SCHEMA = "1"


class DiscoveryError(RuntimeError):
    """Required local hybrid search is unavailable."""


def _weights(*, offline):
    from huggingface_hub import snapshot_download

    return snapshot_download(MODEL, revision=REVISION, local_files_only=offline,
                             allow_patterns=["*.json", "vocab.txt", "model.safetensors"])


def provision():
    _weights(offline=False)


@lru_cache(maxsize=1)
def _encoder():
    from lancedb.embeddings import get_registry

    folder = _weights(offline=True)
    if not (Path(folder) / "model.safetensors").is_file():
        raise FileNotFoundError(folder)
    return get_registry().get("sentence-transformers").create(name=folder, device="cpu")


def require_model(*, load=False):
    try:
        encoder = _encoder()
        if load:
            # Resolve the cached CPU model before accepting HTTP requests.
            encoder.get_embedding_model()
        return encoder
    except Exception as error:
        raise DiscoveryError(
            f"Hybrid search requires local {MODEL} weights. Run ./map-editor setup-search and retry. {error}"
        ) from error


def _members(index, kind, ident):
    seen = {(kind, ident)}
    pending = [(kind, ident)]
    while pending and len(seen) < 25:
        category, key = pending.pop()
        for row in index.ancestry(category, key):
            for child in group_references(category, row["definition"]):
                if child in seen:
                    continue
                seen.add(child)
                yield child[1]
                if child[0] in ("item_group", "monstergroup"):
                    pending.append(child)
                else:
                    data = index.resolved(*child)
                    yield display_text(data.get("name"))
                    yield from names(data.get("material"))
                if len(seen) >= 25:
                    return


def _row(kind, ident, parts, flags=()):
    label = ident.removeprefix("f_").removeprefix("t_").replace("_", " ")
    summary = ". ".join(dict.fromkeys(p.replace("_", " ") for p in [label, *parts] if p))
    # Preserve frequencies for BM25 (a group full of fruit vs. one fruit among many).
    text = " ".join([ident, label, kind, *(p.replace("_", " ") for p in parts if p), *flags])
    return dict(kind=kind, id=ident, text=text, summary=summary)


def documents(repo):
    index = repo.design
    for ident in sorted(index.public["location_function"]):
        function = index.require("location_function", ident)["definition"]
        yield _row("location_function", ident, [function["purpose"]])
    for kind in ("terrain", "furniture", "item", "item_group", "monstergroup"):
        for ident in sorted(index.public[kind]):
            data = index.resolved(kind, ident)
            meta = index.metadata(kind, ident)
            parts = [display_text(data.get(k)) for k in ("name", "description", "purpose")]
            if description := meta.get("description"):
                parts.append(description)
            parts.extend(names(data.get("material")))
            for key in ("roles", "activities", "storage_roles", "terrain_roles"):
                parts.extend(names(meta.get(key)))
            if kind == "monstergroup":
                parts.extend(names(meta.get("uses")))
            flags = ()
            if kind in ("terrain", "furniture"):
                flags = repo.tile_catalog.get(ident, {}).get("flags", ())
            elif kind in ("item_group", "monstergroup"):
                parts.extend(_members(index, kind, ident))
            yield _row(kind, ident, parts, flags)
    for ident in sorted(repo.assets["vehicle"]):
        details = repo.asset_details.get(("vehicle", ident), {})
        name = display_text(details.get("name")) or ident.replace("_", " ")
        meta = index.metadata("vehicle", ident)
        if meta["placement"] == "internal":
            continue
        labels = [*index.descriptions("vehicle", ident), *meta["roles"]]
        row = _row("vehicle", ident, [name, *labels])
        if parts := repo.vehicle_footprints.get(ident):
            # Keep prototype IDs searchable without repeating the name in the embedding.
            unit = "tile" if len(parts) == 1 else "tiles"
            row["summary"] = " ".join([f"{name} occupies {len(parts)} {unit}.",
                                       *(s.replace("_", " ") for s in labels)])
        yield row
    library = repo.arrangements
    for ident, layout in sorted(library.layouts.items()):
        parts = [layout.purpose, *layout.activities, *layout.tags]
        fixtures = []
        if stamp := library.stamp(layout):
            fixtures.extend(stamp["legend"].values())
        if detail := library.details.get(ident):
            fixtures.extend(f for _, f in detail[1].values() if f)
        for asset in fixtures:
            parts.extend([asset, repo.tile_catalog.get(asset, {}).get("name")])
        if layout.placement:
            parts.extend(f"{n} {unit}" for unit, n in layout.placement.capacity.items())
        yield _row("arrangement", ident, parts)


class Discovery:
    def __init__(self, repo):
        self.repo = repo
        self.table = None

    def _open(self):
        import lancedb
        from lancedb.index import FTS

        rows = list(documents(self.repo))
        digest = hashlib.sha256(json.dumps([SCHEMA, REVISION, rows]).encode()).hexdigest()
        cache = Path(os.getenv("XDG_CACHE_HOME", Path.home() / ".cache"))
        db = lancedb.connect(cache / "cataclysm" / "map-editor")
        name = "catalog_" + digest
        if name in db.list_tables(limit=None).tables:
            table = db.open_table(name)
        else:
            table = db.create_table(name, rows, exist_ok=True)
        if not table.list_indices():
            table.create_index("text", config=FTS(stem=True, remove_stop_words=True), replace=True)
        return table

    def _vector(self, query):
        import pyarrow as pa

        encoder = require_model()
        if "vector" not in self.table.schema.names:
            texts = self.table.to_arrow()["summary"].to_pylist()
            vectors = encoder.compute_source_embeddings(texts)
            self.table.add_columns(pa.table({"vector": pa.array(vectors, type=pa.list_(pa.float32(), 384))}))
        return encoder.compute_query_embeddings([query])[0]

    def _has_design_phrase(self, hits, query):
        phrase = re.compile(r"(?<!\w)" + re.escape(query.casefold()) + r"(?!\w)")
        for hit in hits:
            if hit["kind"] in ("terrain", "furniture", "item", "vehicle"):
                meta = self.repo.design.metadata(hit["kind"], hit["id"])
                if meta.get("placement") != "internal" and phrase.search(meta.get("description", "").casefold()):
                    return True
        return False

    def search(self, kinds, query):
        from lancedb.query import MatchQuery

        with self.repo.lock:
            if self.table is None:
                self.table = self._open()
            table = self.table
            where = "kind IN (" + ", ".join(repr(k) for k in kinds) + ")"
            terms = re.findall(r"[^\W_]+", query.casefold())
            text = " ".join(w for w in terms if w not in {"f", "t"})
            if not text:
                return []
            # Exhaust the requested kinds so filters, offsets and cursors see the full ranking.
            limit = table.count_rows()
            try:
                vector = self._vector(query)

                def hybrid(keywords):
                    hits = (table.search(query_type="hybrid").vector(vector).text(keywords)
                            .distance_type("cosine").distance_range(upper_bound=0.33)
                            .where(where).limit(limit).to_arrow())
                    return hits.select(["kind", "id", "_relevance_score"]).to_pylist()

                broad = hybrid(text)
                if " " not in text or not self._has_design_phrase(broad, query):
                    return broad

                # Require complete lexical evidence for fusion, keeping semantic hits
                # and all remaining partial matches available to filters and paging.
                primary = hybrid(MatchQuery(text, "text", operator="AND"))
                seen = {(row["kind"], row["id"]) for row in primary}
                return primary + [dict(row, fallback=True) for row in broad if (row["kind"], row["id"]) not in seen]
            except DiscoveryError:
                raise
            except Exception as error:
                raise DiscoveryError(f"Local hybrid search failed. {error}") from error

    def rank_assets(self, kinds, query, eligible, preference=lambda kind, ident: ()):
        """Keep native categories distinct even when their IDs coincide."""
        q = query.strip().casefold()
        scores = {}
        if q:
            for row in self.search(kinds, q):
                scores[row["kind"], row["id"]] = (row.get("fallback", False), -row["_relevance_score"])
            eligible = (key for key in eligible if key in scores or q in key[1].casefold())

        def priority(key):
            kind, ident = key
            exact_name = False
            if q:
                asset = (self.repo.tile_catalog[ident] if kind in ("terrain", "furniture")
                         else self.repo.asset_details.get(key, {}))
                exact_name = display_text(asset.get("name")).strip().casefold() == q
            return (ident.casefold() != q, not exact_name, scores.get(key, (True, 0)),
                    preference(kind, ident), ident, kind)

        return sorted(eligible, key=priority)

    def rank(self, kinds, query, eligible, preference=lambda ident: ()):
        kind, = kinds
        ranked = self.rank_assets(kinds, query, ((kind, i) for i in eligible), lambda _, i: preference(i))
        return [ident for _, ident in ranked]


class Preferences:
    """Advisory ordering only. Callers own eligibility and placement."""

    def __init__(self, contract=None, site=None, focus=None):
        contract = contract or {}
        function = contract.get("function", {})
        self.setting = function.get("placement_context")
        self.tags = set(function.get("id", "").split("_"))
        self.required = set(function.get("required_activities", ()))
        self.active = self.required | set(function.get("optional_activities", ()))
        self.stocking = {a["id"]: set(a.get("stocking", {})) for a in contract.get("activities", ())}
        self.related = set().union(*self.stocking.values())
        self.primary = set().union(*(self.stocking.get(a, set()) for a in self.required))
        self.missing = set()
        if site and site.design_summary:
            for space, activities in site.design_summary.get("activity_coverage", {}).items():
                if focus and space not in focus:
                    continue
                for coverage in activities.values():
                    self.missing.update(coverage["missing_roles"])
                    for rule in coverage["alternatives"]:
                        if rule["missing"]:
                            self.missing.update(rule["any_of"])

    def asset(self, meta, activity=None):
        roles = set(meta.get("roles", ()))
        primary = {activity} if activity else self.required
        stocked = self.stocking.get(activity) or self.primary
        contexts = meta.get("contexts", ())
        return (self.setting is not None and self.setting not in contexts and "universal" not in contexts,
                not roles.intersection(self.missing), not primary.intersection(meta.get("activities", ())),
                not roles.intersection(stocked), not self.active.intersection(meta.get("activities", ())),
                meta.get("placement") != "normal", -len(roles & self.related))
