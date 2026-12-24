# Change weather and world conditions

[Base weather](../../data/json/base_weather.json) supplies patterns and starting
conditions; [weather types](../../data/json/weather_type.json) determine which weather is
eligible and what it does. Eligibility is not selection: the last eligible type in the
base weather list wins. If none qualifies, the selection is `none`.

The [map generation baseline](tune-regional-generation.md) selects a single base
weather definition. [World types](../../data/json/world_types.json) can still set
different sunrise and sunset times without changing that climate.

Check just inside and outside the intended conditions, including ordering against any
overlapping type. Verify a simulation effect and the visible weather separately.
