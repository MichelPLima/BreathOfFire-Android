from dataclasses import dataclass

from Options import DeathLink, PerGameCommonOptions, Toggle


class ProgressionInWorld(Toggle):
    """Let other games' progression items be placed in Breath of Fire's chests. Off by default: the world has no
    region logic yet, so a progression item could sit deep in the late game. Places that close for good (Nanai,
    the Stone Robot, the Dark Dragon ship, the dreams, the Pagoda, Scande and the Obelisk) never hold one either way."""
    display_name = "Progression Items in Breath of Fire"


@dataclass
class BofOptions(PerGameCommonOptions):
    progression_in_world: ProgressionInWorld
    death_link: DeathLink
