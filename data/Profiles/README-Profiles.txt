Heartbound - profiles for your own characters (since 1.2.5)
============================================================

Your mod can give its own NPCs a fixed Heartbound character, the same way Heartbound
does it for Elisif, Ysolda, Mjoll and the others. Put a .json file into

    Data/SKSE/Plugins/Herzensband/Profiles/

Heartbound reads every .json file in this folder when the game data has loaded.
If your plugin is not active, the profile is skipped (see HerzensbandCore.log).

One file can hold one profile, or a list:

{
  "plugin": "MyMod.esp",
  "profiles": [
    {
      "base": "0x000D62",
      "name": "Ylva",
      "personality": "Playful",
      "likes": "flowers",
      "dislikes": "weapons",
      "libido": 55,
      "orientation": "bi",
      "poly": false,
      "reunion": "There you are! I was starting to think you'd forgotten the way back.",
      "confess": "I keep finding reasons to be wherever you are. I think I love you.",
      "invite": "My room is at the end of the hall. Come tonight, when the house is quiet."
    }
  ]
}

base         FormID of the NPC's base record (ActorBase) in your plugin. The load-order
             byte is ignored, so "0x000D62", "0x01000D62" and "FE000D62" all work.
             Light plugins (ESL/ESPFE): use the 3-digit local ID, e.g. "0x000801".
name         Only for the log.
personality  Shy, Passionate, Romantic, Playful, Proud, Devoted, Bold, Infatuated,
             Commanding, Domineering, Clingy, Fickle, Aloof, Guilt-tripping.
             Unknown or missing: Romantic.
likes        Favourite gift kind: jewelry, flowers, food, books, weapons, clothing, potions.
dislikes     Gift kind they don't like (same list).
libido       0 to 100 (default 50).
orientation  straight, bi or gay (default bi). Only used when the player has
             "NPC orientation" switched on in the Heartbound menu.
poly         true: open to sharing you with others.
reunion      Optional. Said when you come back after a long time.
confess      Optional. Their own confession of love.
invite       Optional. With this line they can secretly invite you to their chambers,
             even if they live in an inn or a castle.

Heartbound's own profiles win: a base that Heartbound already knows keeps its
built-in character. Each base can have one profile; the first file read wins.

Easier: the optional "Heartbound Profile Editor" (on the Heartbound Nexus page, Files)
lists the people in your plugin and writes this file for you.
