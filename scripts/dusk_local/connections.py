"""Cardinal connections for pre-rendered local tiles."""

# Direction bits in get_rotation_and_subtile, in renderer rotation order.
S, E, W, N = 1, 2, 4, 8
SUBTILES = {
    "unconnected": (0,),
    "end_piece": (S, E, N, W),
    "edge": (S | N, E | W),
    "corner": (S | E, N | E, N | W, S | W),
    "t_connection": (S | E | W, S | E | N, E | W | N, S | W | N),
    "center": (S | E | W | N,),
}
