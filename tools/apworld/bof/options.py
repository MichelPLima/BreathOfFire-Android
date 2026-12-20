from dataclasses import dataclass

from Options import PerGameCommonOptions, Toggle


class ProgressionInWorld(Toggle):
    """Let other games' progression items be placed in Breath of Fire. Off by default: until the game's
    missable and late locations are mapped, Breath of Fire holds only filler and useful items, so no other
    game can be blocked by a chest the player can no longer reach."""
    display_name = "Progression Items in Breath of Fire"


@dataclass
class BofOptions(PerGameCommonOptions):
    progression_in_world: ProgressionInWorld
