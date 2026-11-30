#pragma once

class avatar;
class game;

/// Return the avatar belonging to the specified game.
auto get_session_avatar(game& session) -> avatar&;
