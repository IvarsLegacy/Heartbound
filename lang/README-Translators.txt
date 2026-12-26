Heartbound - translating it into your language
=============================================

Heartbound shows all of its own text (menus, questions, help, messages, the MCM page) from
translation files. You can translate it without touching the DLL or the scripts, and share
your translation as a separate download. Translations are welcome - Heartbound is GPL-3.0,
please credit Heartbound and link its Nexus page.

The voice recordings stay English. Everything written on screen can be translated.


1. Menus, questions, help and messages
--------------------------------------
File:  SKSE/Plugins/Herzensband/Translations/TEMPLATE.json  (in the Heartbound download)

- Copy it and name the copy after your game language, as Skyrim calls it in Skyrim.ini
  (sLanguage): GERMAN.json, FRENCH.json, ITALIAN.json, SPANISH.json, POLISH.json, RUSSIAN.json,
  CZECH.json, JAPANESE.json, CHINESE.json ...
- Each line is  "English text": "English text".  Replace the RIGHT side with your translation.
  Never change the left side - it is how Heartbound finds the text.
- Lines you leave as they are stay English. You can translate a part and add the rest later.
- Lines starting with "_" are notes (file names, sections). They are ignored.
- Save as UTF-8 (any text editor that can save UTF-8: Notepad, Notepad++, VS Code).
  Keep it valid JSON: quotes inside a text are written \"  and a line break is \n.

Or the same as a plain list, like the MCM files (TEMPLATE.txt, also in the download):
- Name it after your language with .txt: GERMAN.txt, CHINESE.txt ...
- One line per text:  English text<TAB>translation.  Replace the text after the TAB; never change
  the English text in front of it. A line break inside a text is written \n.
- Lines starting with # are notes and are ignored.
- UTF-16 LE (like the MCM files) or UTF-8, both work.
- If both a .json and a .txt exist for a language, the lines of the .txt win.

Placeholders - keep them exactly as they are, you may move them within the sentence:
  {n}                 the person's name
  {he} {He} {him} {his} {His} {himself}
                      pronouns - "she/her/herself" for a woman. Their translation is at the end
                      of the file (section "pronouns").
  {0} {1}             a value: a name, a place, a number, a time
  {for a man|for a woman}
                      NEW in your text: Heartbound picks the left word for a man, the right one
                      for a woman. Use this where your language changes more than the pronoun:
                      "{Er|Sie} ist verliebt in dich."  -  "Nimm {seine|ihre} Hand."
                      "{Il est|Elle est} amoureu{x|se}."
  ♥ → “ ” – …         keep them or use your language's own quotes and dashes.

Some texts are a single word that is put together with others by the game ("Nearby", "jealous",
"date", personality names, stage names, "tonight at {0}:00"). Translate them as short labels.

Your language is picked from the game's language automatically. Many Chinese and Japanese games
keep sLanguage=ENGLISH: then Heartbound looks at Skyrim's own names (races, people) and uses
CHINESE or JAPANESE when they are written that way. To test a translation in an
English game, put a file  language.txt  next to it containing just the name, e.g.  GERMAN
(delete it again afterwards).

The game log  Documents/My Games/Skyrim Special Edition/SKSE/HerzensbandCore.log  says how many
texts were loaded ("language GERMAN: 1234 translated texts"), or where the file stops being
readable if there is a JSON mistake.


2. The MCM page
---------------
File:  Interface/Translations/Herzensband_<LANGUAGE>.txt   (e.g. Herzensband_GERMAN.txt)

- The download has one for each game language - all English. Replace the text after the TAB on
  each line; keep the $HB_... key in front.
- This file must stay UTF-16 LE (with BOM), the way Skyrim's own translation files are.
  Notepad: "Save as" → Encoding "UTF-16 LE". xTranslator and similar tools handle it too.
- {} in a line is filled in by the game (the key it conflicts with).


3. Sharing it
-------------
Upload only your translated files (Translations/<LANGUAGE>.json and/or
Interface/Translations/Herzensband_<LANGUAGE>.txt) in the same folders, as a mod that requires
Heartbound. When Heartbound gets new texts in an update, the new lines are added to
TEMPLATE.json; untranslated new lines simply show in English until you add them.
