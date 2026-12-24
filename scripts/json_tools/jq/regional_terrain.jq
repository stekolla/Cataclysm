# List placeholders in the map generation baseline:
# jq -f scripts/json_tools/jq/regional_terrain.jq data/json/regional_map_settings.json

.[]
| select(.type == "region_settings" and .id == "default")
| {id: .id, file: input_filename, terrain: [(.terrain_and_furniture["terrain"] | to_entries[] | .key )], furniture: [(.terrain_and_furniture["furniture"] | to_entries[] | .key )]}
