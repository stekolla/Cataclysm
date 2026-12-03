# Change weather and world conditions

[Base weather](../../data/json/base_weather.json) supplies regional patterns and starting
conditions; [weather types](../../data/json/weather_type.json) determine which weather is
eligible and what it does. Eligibility is not selection: the last eligible type in the
region list wins. If none qualifies, the selection is `none`.

Check [world type settings](../../data/json/world_types.json) when a world-wide rule overrides
the usual light or weather. The [world type loader](../../src/game/world_type.cpp) is the
source for fields and units. Do not document an experimental field as usable unless a
shipped definition and the actual consumer establish its behavior.

Check just inside and outside the intended conditions, including ordering against any
overlapping type. Verify a simulation effect and the visible weather separately.
