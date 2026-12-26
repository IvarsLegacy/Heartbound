Heartbound Profile Editor 1.0 (optional tool for Heartbound 1.2.5 or newer)
===========================================================================

A small Windows program that writes Heartbound profiles for your own NPCs or
for the people of a follower or quest mod - no JSON by hand.

1. Start HeartboundProfileEditor.exe (no install; Windows 10/11 has everything it needs).
2. Browse... picks your plugin (.esp, .esm or .esl). The people in it are listed;
   type in the box above the list to search.
3. Double-click a person: a profile is added with the right FormID.
4. Choose personality, liked and disliked gifts, libido, orientation, poly, and write
   their own reunion line, confession and invitation if you like.
5. File > Save. Put the file into
       Data\SKSE\Plugins\Herzensband\Profiles\
   (with a mod manager: into your own mod, same path). Any name ending in .json.

One file can hold profiles for many people of the same plugin. File > Open loads
a file again to change it. The tab "File preview" shows what will be written.

Heartbound reads the profiles when the game starts. The log
Documents\My Games\Skyrim Special Edition\SKSE\HerzensbandCore.log shows a line
"profile 'Name' (...) from file.json" for every profile it took.
Heartbound's own people (Ysolda, Mjoll ...) keep their built-in character.

The program only reads your plugin; it never changes it.
License: GPL-3.0, like Heartbound. Source: ProfileEditor.cs (build.ps1 builds it).
