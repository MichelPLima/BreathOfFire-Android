from dataclasses import dataclass

from Options import Choice, DeathLink, DefaultOnToggle, PerGameCommonOptions


class KeyItems(Choice):
    """Shuffled: the key items that open the way (Iron Ore, Tablet, Ring Cave Key, Ring, Fife, Statue, Sphere, Maestro,
    Bolster, Rod 5, Pass, and the Dragon Sword, Helmet and Armor) go into the multiworld, and their own spots become
    locations. The world's logic follows the story, so every seed can be finished.
    Vanilla: they stay where the game put them, as in world 0.2.0."""
    display_name = "Key Items"
    option_shuffled = 0
    option_vanilla = 1
    default = 0


class ProgressionInWorld(DefaultOnToggle):
    """Let other games' progression items be placed in Breath of Fire's chests (the logic says how far into the story
    each one is). Off keeps them out; Breath of Fire's own key items are placed either way. Places that close for good
    (Nanai, the Stone Robot, the Dark Dragon ship, the dreams, Tuntar, the Pagoda, Scande and the Obelisk) never hold a
    progression item."""
    display_name = "Progression Items in Breath of Fire"


@dataclass
class BofOptions(PerGameCommonOptions):
    key_items: KeyItems
    progression_in_world: ProgressionInWorld
    death_link: DeathLink
