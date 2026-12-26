Heartbound - date places for your own characters (since 1.2.5)
===============================================================

When a Heartbound partner arranges a secret date, they normally pick their home or a
quiet spot outside. Your mod can offer its own place instead, for example a room in a
bathhouse. Put a .json file into

    Data/SKSE/Plugins/Herzensband/DateSpots/

Heartbound reads every .json file in this folder when the game data has loaded.
If your plugin is not active, the spot is skipped (see HerzensbandCore.log).

{
  "plugin": "MyMod.esp",
  "spots": [
    {
      "ref": "0x0012AB",
      "name": "the Silver Bath",
      "actors": ["0x000D62", "0x000D63"],
      "chance": 100
    }
  ]
}

ref      FormID of a placed reference in your plugin where the date takes place, best
         an XMarkerHeading in the middle of the room. The quest marker points there,
         they wait there and the scene starts there.
name     The place as the player reads it ("Meet me at the Silver Bath").
actors   Base FormIDs (or reference FormIDs) of the people who would meet you there.
         Only these people use the spot.
chance   0 to 100 (default 100): how often they pick this place instead of their usual one.

The load-order byte is ignored ("0x0012AB", "0x010012AB" and "FE0012AB" all work).
A spot can also name its own "plugin", for references from another plugin.
If several spots fit one person, Heartbound picks one at random.
