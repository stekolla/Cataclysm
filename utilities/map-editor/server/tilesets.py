"""Discover orthographic tilesets and serve only their configured PNG atlases."""

import json
import struct
from pathlib import Path
from urllib.parse import urlencode


class Tilesets:
    def __init__(self, root, overlays=()):
        self.root = root / "gfx"
        overlay_root = root / "data/json/external_tileset"
        self.configs = {}
        self.warnings = []
        if not self.root.is_dir():
            return
        for descriptor in sorted(self.root.glob("*/tileset.txt")):
            try:
                if not descriptor.resolve().is_relative_to(self.root):
                    raise ValueError("Tileset descriptor escapes gfx.")
                info = {}
                for line in descriptor.read_text(encoding="utf-8").splitlines():
                    if line and not line.startswith("#"):
                        key, sep, value = line.partition(":")
                        if sep:
                            info[key.strip()] = value.strip()
                folder = descriptor.parent
                config = json.loads(self._file(folder, info.get("JSON", "tile_config.json")).read_bytes())
                if any(tile.get("iso") or tile.get("isometric") for tile in config["tile_info"]):
                    continue
                if not (config.get("tiles-new") or config.get("tiles")):
                    raise ValueError("Tileset has no atlas definitions.")
                id_ = folder.name
                atlases = {}
                parts = config.get("tiles-new")
                if not parts:
                    parts = [{"file": info.get("TILESET", "tiles.png"), "tiles": config["tiles"]}]
                    config["tiles-new"] = parts
                base_count = len(parts)
                for group in overlays:
                    if info.get("NAME") in group.get("compatibility", ()):
                        parts.extend({**part, "overlay_start": n == 0}
                                     for n, part in enumerate(group["tiles-new"]))
                for index, part in enumerate(parts):
                    key = part["file"]
                    if index < base_count:
                        path = self._file(folder, key)
                    else:
                        path = self._file(overlay_root, str(Path(key).relative_to("external_tileset")))
                    if not path.exists() and part.get("ascii") and not part.get("tiles"):
                        continue
                    if path.suffix.lower() != ".png":
                        raise ValueError(f"Unsupported atlas format: {key}.")
                    with path.open("rb") as atlas:
                        header = atlas.read(24)
                    if len(header) != 24 or header[:8] != b"\x89PNG\r\n\x1a\n" or header[12:16] != b"IHDR":
                        raise ValueError(f"Invalid PNG header: {key}.")
                    width, height = struct.unpack(">II", header[16:])
                    atlases[key] = (path, {
                        "url": "/api/atlas?" + urlencode({"id": id_, "file": key}),
                        "width": width, "height": height,
                    })
                self.configs[id_] = (info.get("VIEW", id_), config, atlases)
            except (OSError, ValueError, KeyError, TypeError) as error:
                self.warnings.append(f"Could not index tileset {descriptor.parent.name}: {error}")

    @staticmethod
    def _file(folder, name):
        if not isinstance(name, str):
            raise ValueError("Invalid tileset filename.")
        relative = Path(name)
        path = (folder / relative).resolve()
        if relative.is_absolute() or ".." in relative.parts or not path.is_relative_to(folder):
            raise ValueError("Tileset file escapes its directory.")
        return path

    def list(self):
        return [{"id": id_, "name": name} for id_, (name, _, _) in self.configs.items()]

    def get(self, id_):
        if id_ not in self.configs:
            raise ValueError(f"Unknown or unsupported tileset: {id_!r}.")
        _, config, atlases = self.configs[id_]
        return {"config": config, "atlases": {key: meta for key, (_, meta) in atlases.items()}}

    def atlas(self, id_, file):
        if id_ not in self.configs or file not in self.configs[id_][2]:
            raise ValueError("Unknown atlas for this tileset.")
        path = self.configs[id_][2][file][0]
        if path.resolve() != path:
            raise ValueError("The configured atlas changed; refresh the index.")
        return path
