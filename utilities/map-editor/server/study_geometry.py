"""Edits to a copy of ordinary PlanGeometry, before wall tracing and full construction."""

from typing import Literal

from pydantic import Field

from .construction import Footprint
from .design import Model, Name, SpatialError, plate_outline, polygon


def outline(cells):
    corners = plate_outline({(x, y, 0) for x, y in cells})
    if not corners:
        raise SpatialError("geometry", "Keep one connected space without holes and at most 24 corners.")
    if len(corners) == 4:
        xs, ys = zip(*corners)
        return {"rect": [min(xs), min(ys), max(xs), max(ys)]}
    return {"polygon": corners}


class ShapeChange(Model):
    space: Name
    operation: Literal["cut", "extend", "partition", "resize"]
    rect: tuple[int, int, int, int] | None = None
    edge: Literal["north", "south", "east", "west"] | None = None
    by: int = Field(default=0, ge=-24, le=24)
    neighbor: Name | None = None

    def apply(self, levels):
        found = [(level, room) for _, level in levels for room in level.spaces if room.name == self.space]
        if len(found) != 1:
            raise SpatialError("geometry", f"Expected one space named {self.space}.")
        level, room = found[0]
        if self.operation in {"cut", "extend"}:
            if self.rect is None:
                raise SpatialError("geometry", "Specify the half-open rectangle to remove or add.")
            cells = polygon(room.outline())
            block = polygon(Footprint(rect=self.rect).outline())
            change = outline(cells - block if self.operation == "cut" else cells | block)
            room.rect, room.polygon = change.get("rect"), change.get("polygon")
            return
        if not room.rect or not self.edge or not self.by:
            raise SpatialError("geometry", "Give a rectangular space, edge and nonzero change.")
        side = ("west", "north", "east", "south").index(self.edge)
        axis = side % 2
        low, high = room.rect[1 - axis], room.rect[3 - axis]
        wall = room.rect[side] - int(side < 2)
        delta = self.by * (-1 if side < 2 else 1)
        if self.operation == "partition":
            peer = next((s for s in level.spaces if s.name == self.neighbor), None)
            opposite = (side + 2) % 4
            if (not peer or not peer.rect or peer.rect[opposite] - int(opposite < 2) != wall
                    or (peer.rect[1 - axis], peer.rect[3 - axis]) != (low, high)):
                raise SpatialError("geometry", "Partition needs a named rectangular neighbor sharing the full wall.")
            peer.rect = moved(peer.rect, opposite, delta)
        room.rect = moved(room.rect, side, delta)
        # Traced side walls regenerate. Carry windows, explicit spans and doors on the displaced face.
        for span in [*level.openings, *level.boundaries]:
            if (span.start[axis] == span.end[axis] == wall
                    and all(low <= p[1 - axis] < high for p in (span.start, span.end))):
                span.start = moved(span.start, axis, delta)
                span.end = moved(span.end, axis, delta)
        for fixture in level.fixtures:
            if fixture.at[axis] == wall and low <= fixture.at[1 - axis] < high:
                fixture.at = moved(fixture.at, axis, delta)


def moved(coords, index, delta):
    return tuple(v + delta if i == index else v for i, v in enumerate(coords))
