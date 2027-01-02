"""Check that editor previews receive display-ready atlas pixels."""

import json
from io import BytesIO

from PIL import Image

from server.tilesets import Tilesets


def test_atlas_content_resolves_cross_sheet_components(tmp_path):
    folder = tmp_path / "gfx" / "cataclysm_dusk"
    folder.mkdir(parents=True)
    (folder / "tileset.txt").write_text("JSON: tile_config.json\n", encoding="utf-8")
    config = {
        "tile_info": [{"width": 2, "height": 1}],
        "tiles-new": [
            {
                "file": "body.png",
                "tiles": [{"id": "body", "fg": 0}],
                "sprite_layers": {"exports": [0], "variants": [], "palettes": []},
            },
            {
                "file": "detail.png",
                "tiles": [{"id": "painted", "fg": 1}],
                "sprite_layers": {"exports": [], "variants": [[0, 1, 0]], "palettes": [[0x010203, 0x040506]]},
            },
        ],
    }
    (folder / "tile_config.json").write_text(json.dumps(config), encoding="utf-8")
    body = Image.new("RGBA", (2, 1), (1, 2, 3, 255))
    body.save(folder / "body.png")
    detail = Image.new("RGBA", (2, 1))
    detail.putpixel((1, 0), (255, 0, 255, 255))
    detail.save(folder / "detail.png")

    tilesets = Tilesets(tmp_path)
    assert tilesets.get()["config"] == config
    assert tilesets.atlas_content("local", "body.png") == folder / "body.png"
    with Image.open(BytesIO(tilesets.atlas_content("local", "detail.png"))) as resolved:
        assert resolved.get_flattened_data() == ((4, 5, 6, 255), (0, 0, 0, 0))
