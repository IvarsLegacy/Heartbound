Heartbound - how attractive, fearsome and revealing your outfits are (since 1.2.5)
===================================================================================

Heartbound judges every piece the player wears, like in Fable:

  attraction  -10..10   fine clothes draw eyes, rags put people off
  fear          0..30   intimidating armor: the bold like it, the shy shrink back
  reveal        0..10   how much skin it shows: desire draws some people in, the shy and the
                        proper are put off - above all in a temple or a castle

Without help it guesses: from the material, from Skyrim's own keywords (ClothingRich,
ClothingPoor), from the Outfit Recognition Framework (ORF) keywords and its patches,
from SexLab Aroused keywords, and from English words in the name. Clothes that are not
armor start above armor; elegant dresses and suits higher still.

Your outfit mod can say exactly what its pieces are like. Put a .json file into

    Data/SKSE/Plugins/Herzensband/Outfits/

Heartbound reads every .json file in this folder when the game data has loaded.
If your plugin is not active, the file is skipped (see HerzensbandCore.log).

{
  "plugin": "MyOutfits.esp",
  "default": [2, 0, 0],
  "words": {
    "ball gown":   [9, 0, 1],
    "lingerie":    [4, 0, 8],
    "dress":       [6, 0, 0]
  },
  "items": {
    "0x000D62": [10, 0, 2],
    "0x000D63": [0, 12, 0]
  }
}

Each value is [attraction, fear, reveal].

plugin   The file name of your plugin (.esp, .esm or .esl).
default  Every body piece of the plugin that no word or item names. Leave it out to let
         Heartbound guess those pieces itself.
words    Body pieces whose name contains the word (any case). The first word that fits
         wins, so put the special ones ("wedding dress") before the general ones ("dress").
items    Single pieces by FormID - any slot, also gloves, boots, circlets, jewelry.
         They win over words and default. The load-order byte is ignored
         ("0x000D62", "0x01000D62" and "FE000D62" all work).

"default" and "words" only touch body pieces (slot 32). Name other pieces in "items".
The player's own values (Heartbound menu > Your outfit) always win over this file.

The game log  Documents/My Games/Skyrim Special Edition/SKSE/HerzensbandCore.log  says
how many pieces each file set ("outfit file MyOutfits.json: 40 pieces by name, ...").

You may share such a file with your mod or as a small patch. Heartbound ships files for
some popular outfit mods; you can use them as examples.
