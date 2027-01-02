"""Serve the local and overmap artwork from the built-in Dusk tileset."""

import json
import struct
from io import BytesIO
from pathlib import Path
from urllib.parse import urlencode

from PIL import Image

from .repository import ROOT  # makes the repository scripts importable
from sprite_layers import restore


class Tilesets:
    def __init__(self, root=ROOT):
        self.configs = {}
        self.composed_pngs = {}
        self.warnings = []
        gfx = root / "gfx"
        if not gfx.is_dir():
            return
        for view, directory in (("local", "cataclysm_dusk"), ("overmap", "cataclysm_dusk_overmap")):
            folder = gfx / directory
            try:
                descriptor = self._file(folder, "tileset.txt")
                info = {}
                for line in descriptor.read_text(encoding="utf-8").splitlines():
                    if line and not line.startswith("#"):
                        key, sep, value = line.partition(":")
                        if sep:
                            info[key.strip()] = value.strip()
                config = json.loads(self._file(folder, info.get("JSON", "tile_config.json")).read_bytes())
                if any(tile.get("iso") or tile.get("isometric") for tile in config["tile_info"]):
                    raise ValueError("Expected orthographic artwork.")
                parts = config["tiles-new"]
                if not parts:
                    raise ValueError("Dusk has no atlas definitions.")
                atlases = {}
                composed = {}
                shared = {}
                offset = 0
                tile_info = config["tile_info"][0]
                for part in parts:
                    key = part["file"]
                    path = self._file(folder, key)
                    if not path.exists() and part.get("ascii") and not part.get("tiles"):
                        continue
                    if path.suffix.lower() != ".png":
                        raise ValueError(f"Unsupported atlas format: {key}.")
                    with path.open("rb") as atlas:
                        header = atlas.read(24)
                    if len(header) != 24 or header[:8] != b"\x89PNG\r\n\x1a\n" or header[12:16] != b"IHDR":
                        raise ValueError(f"Invalid PNG header: {key}.")
                    width, height = struct.unpack(">II", header[16:])
                    size = (
                        part.get("sprite_width", tile_info["width"]),
                        part.get("sprite_height", tile_info["height"]),
                    )
                    if min(size) <= 0:
                        raise ValueError(f"Invalid sprite dimensions: {key}.")
                    if layers := part.get("sprite_layers"):
                        with Image.open(path) as packed:
                            resolved = packed.convert("RGBA")
                        restore(resolved, size, offset, layers, shared)
                        if layers["variants"]:
                            buffer = BytesIO()
                            resolved.save(buffer, format="PNG")
                            composed[key] = buffer.getvalue()
                    offset += (width // size[0]) * (height // size[1])
                    atlases[key] = (path, {
                        "url": "/api/atlas?" + urlencode({"view": view, "file": key}),
                        "width": width, "height": height,
                    })
                self.configs[view] = config, atlases
                self.composed_pngs[view] = composed
            except (OSError, ValueError, KeyError, TypeError, IndexError) as error:
                self.warnings.append(f"Could not load Dusk {view} art: {error}")

    @staticmethod
    def _file(folder, name):
        if not isinstance(name, str):
            raise ValueError("Invalid atlas filename.")
        relative = Path(name)
        path = (folder / relative).resolve()
        if relative.is_absolute() or ".." in relative.parts or not path.is_relative_to(folder):
            raise ValueError("Dusk artwork path escapes its directory.")
        return path

    def get(self, view="local"):
        if view not in self.configs:
            raise ValueError(f"Dusk {view} artwork is unavailable.")
        config, atlases = self.configs[view]
        return {"config": config, "atlases": {key: meta for key, (_, meta) in atlases.items()}}

    def atlas(self, view, file):
        if view not in self.configs or file not in self.configs[view][1]:
            raise ValueError("Unknown Dusk atlas.")
        path = self.configs[view][1][file][0]
        if path.resolve() != path:
            raise ValueError("The configured atlas changed; refresh the index.")
        return path

    def atlas_content(self, view, file):
        """Return display-ready PNG bytes or a directly usable atlas path."""
        path = self.atlas(view, file)
        return self.composed_pngs[view].get(file, path)
