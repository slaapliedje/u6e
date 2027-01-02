#N u6e - Ultima VI for the Atari ST, TT and Falcon
#A u6e - Ultima VI for the Atari ST, TT and Falcon, and the Amiga
Version @VER@ - TEST RELEASE

A new engine for Ultima VI: The False Prophet, playable from the intro
to the ending. It also runs Savage Empire and Martian Dreams. You need
your own copy of the DOS games (GOG sells them). This package contains
no game data.

INSTALL WITH THE PC INSTALLER (new)
#N   1. Unpack this whole package on your PC and put the Atari's card in it.
#A   1. Unpack this whole package on your PC and put the card for your Atari
#A      or Amiga in it.
  2. Windows: start U6E-INSTALL.EXE. Windows may warn that the publisher
     is unknown: choose "More info", then "Run anyway".
     Linux: run ./u6e-install-linux in a terminal.
  3. It looks for your DOS games (GOG's usual folders, or tell it where),
     asks which computer you have and which card, converts the games on
     the PC and copies what the game needs, one folder per game. Your DOS
     files stay as they are, and so do saved games already on the card.
  4. Eject the card. On the Atari, open the game's folder and start the
     program.
#A      On the Amiga, copy the game's drawer to the hard disk, open it and
#A      start the program.

  The card needs a partition your PC can open and your Atari can read:
  FAT16 for TOS. The installer says so if it is FAT32 or exFAT.
  If the Atari's card holds hard disk images (ZuluSCSI, MiSTer and the
  like), choose the image instead of the card, then a partition in it. Such
  images work on a MiSTer's Atari ST core and in emulators; nobody has
  tried one with a real card in a real Atari yet, so say yes when the
  installer offers to copy the image to your PC first.
#A
#A   For the Amiga the installer writes to a card or a folder, not into a
#A   hard disk image. Workbench 3.2 reads a FAT16 card itself (CrossDOS),
#A   once your card reader's driver is set up. For FAT32, or an older
#A   Workbench, get fat95 from Aminet. If the drawer looks empty there,
#A   choose Window > Show > All Files. For an emulator, let it write into a
#A   folder and give the emulator that folder as a hard drive.
#A
  There is no Mac version yet. From the ST floppies, install by hand.

UPGRADING
  From 0.9.14: replace the programs in each game's folder. Nothing needs
  converting again, and saved games carry on.
  From 0.9.9 up to 0.9.13: the same, but Ultima VI must be converted
  once more, for its new title screens, introduction and ending: run the
  PC installer again, or replace CONVERT.TOS too and start the game with
  your DOS files beside it. The program notices and offers to do it.
  From 0.9.8 or older: replace the programs and CONVERT.TOS, or run the
  PC installer again. Savage Empire and Martian Dreams must be converted
  once more: older versions made faulty data for them, and a new game
  did not start properly. The program notices and offers to do it. Games
  saved from such a start can't be repaired: begin again. Ultima VI's
  saved games carry on.

INSTALL BY HAND
  1. Make a folder on your hard drive or CF card, with about 14 MB free:
     10 MB for the DOS files and 4 MB for the conversion.
  2. Copy every file from your DOS ULTIMA6 folder into it.
  3. Copy the program for your machine and CONVERT.TOS into it, from
     the ULTIMA6 folder of this package:

       ST, STE, Mega ST (4 MB)            GAMEST.PRG
       TT, Falcon, 68020+ graphics card   GAME.PRG
       Graphics card on a 68000           GAMEVC.PRG

     Each game has its own programs, so that none carries the others'
     code: the SAVAGE folder holds Savage Empire's, the MARTIAN folder
     Martian Dreams'. Install those the same way, each game in its own
     folder with its DOS files. Their conversions need about 3.7 MB
     (Savage Empire) and 5.6 MB (Martian Dreams) besides the DOS files.

  4. Run the program from the desktop. The first time, it offers to
     convert your files and says how long that takes: about 8 minutes
     on an ST, 1 to 2 minutes on a TT or Falcon (Savage Empire and
     Martian Dreams: 2 to 3 minutes on an ST, under half a minute on a
     TT or Falcon). It then starts the game.

#A AMIGA (PREVIEW)
#A   This is the first Amiga version. It plays all three games in an
#A   emulator and on a MiSTer, but nobody has tried it on a real Amiga
#A   yet. Please tell us how it does on yours.
#A
#A   Needs Kickstart 2.0 or later and 4 MB of fast RAM besides the
#A   chip RAM (1 MB is enough). No FPU.
#A   Each game folder of this package holds two programs:
#A
#A       68020 or better (A1200, A4000)     U6E
#A       68000 or 68010 (A500, A600, A2000) U6E68000
#A
#A   The PC installer (above) does all the rest on your PC. By hand:
#A
#A   1. Make a drawer on your hard drive with about 15 MB free and copy
#A      every file from your DOS ULTIMA6 folder into it.
#A   2. Copy the program for your Amiga, CONVERT and their .info files
#A      into it, from the ULTIMA6 folder of this package (SAVAGE and
#A      MARTIAN for the other games).
#A   3. Double-click the program. The first time, it offers to convert
#A      your files and says how long that takes: about 2 minutes on an
#A      A1200 with fast RAM, 7 to 10 on a 7 MHz 68000 (less for the
#A      other two games). It then starts the game.
#A
#A   The picture: AGA (A1200, A4000) shows the 256 colours. With the
#A   original chipsets a 68020 shows 32 colours in play and 16 in the
#A   cutscenes, a 68000 shows 16. A graphics card (tested with
#A   Picasso96) shows the 256 colours and is used on its own on an OCS
#A   or ECS machine; an empty file RTG.REQ beside the game puts an AGA
#A   machine on its card, NATIVE.REQ keeps any machine on the chipset.
#A   Paula plays the songs and effects, MIDI goes out of the serial
#A   port, and F9 cycles the sources as on the Atari.
#A
PLAY
  Arrow keys walk. The first letter of a command starts it:
    A)ttack  C)ast  T)alk  L)ook  G)et  D)rop  U)se  M)ove  R)est
    S)ave     B turns combat mode on and off.
  Click a member in the party roster to open their inventory, or press
  Tab (* on the keypad flips portrait and inventory). Select a thing
  there to ready it, or a readied thing to take it off.
  Commands that need a direction or a target take the arrow keys, or a
  crosshair and then Return. For something you carry, press Tab during
  the command and pick it in the inventory (D)rop starts there), or click
  it. Esc cancels. With nothing to cancel it asks whether to quit. The
  mouse works on the command bar, the party roster and the map.

JAGUAR PAD (1040 STE AND FALCON)
  A Jaguar pad in either enhanced joystick port plays beside the keyboard
  (the Mega STE and TT have no such ports). The pad walks and steers the
  crosshair as the arrow keys do. C is Return, B is Tab. Hold A and the
  pad moves the mouse pointer instead, with C and B as the left and right
  buttons; Option swaps the two. The keypad's 1 to 9 and 0 are the
  command bar's icons in order: 1 Attack, 2 Cast, 3 Talk, 4 Look, 5 Get,
  6 Drop, 7 Move, 8 Use, 9 Rest, 0 combat mode. * is Esc, # passes a
  turn (Space), and Pause opens the save page. Conversations still need
  the keyboard to type what you say.

TRANSFER A CHARACTER
  The title menu can bring your Avatar over from Ultima IV or Ultima V,
  ST or DOS. Press a drive letter to search that disk, or Return to use
  the game folder, where you can copy SAVED.GAM (Ultima V), ROST.BIN
  (Ultima IV, ST) or PARTY.SAV (Ultima IV, DOS).

SOUND
  Ctrl-Z turns the sound off and on, as in the original. F9 picks the
  music source, in the menus too.

SAVED GAMES
  S saves and Ctrl-R restores. Each opens a page of 8 slots: Up, Down or
  1-8 pick one, Enter acts, Esc cancels. Journey Onward resumes the slot
  you used last. Each slot keeps its two previous saves too (in Restore,
  Left and Right pick them), so one bad save need not cost you the game.

MAGIC
  As in the original, you begin with no spellbook and no reagents. Look
  around Lord British's castle for a book, Get it, and ready it: C)ast
  asks for a readied book. Reagents are found or bought, and your level
  limits the circles you can cast. Mages sell spells as parchments. Put
  one in your book yourself: press M, then Tab, the parchment in the
  inventory, and Return.

MUSIC
  Have the ST disks? Copy U.PRG from them next to the game and you get the
  ST release's own chip tunes too (the default without DMA sound).
  The YM2149 sound chip plays the original songs by default. F9 cycles
  through the sources: automatic, Roland MT-32 or General MIDI on the
  MIDI port, DMA sound, YM2149. The choice is saved in MIDI.CFG.

KNOWN LIMITS
  - Tested in the Hatari emulator on TOS 1.04, 3.06 and 4.04, and under
    MiNT with XaAES and MagiC 6.2, on a MiSTer as a Mega STe, and by
    a player on a Mega STe and a STacy.
    Real-machine reports are very welcome.
#A   - The Amiga version is a preview: tested in the Amiberry emulator
#A     (A1200 and A500, Kickstart 3.2) and on a MiSTer as a 7 MHz 68000
#A     with 1 MB of chip and 8 MB of fast RAM (Kickstart 3.1). On such a
#A     68000, opening a talk in Ultima VI takes about 2 seconds, and a
#A     turn in a fight with several foes 3 to 6.
  - On a plain 8 MHz ST or STE, a turn in a fight with several foes takes
    2 to 5 seconds.
  - A TT with 4 MB and no TT-RAM draws on one screen to save
    memory, so a cutscene can tear.
  - MagiC on a 4 MB ST leaves too little memory for the game: start
    the ST without MagiC.
  - Savage Empire and Martian Dreams have each been played from start
    to finish by our test bot, on the ST and on the TT/Falcon program,
    but hardly by people: new games of theirs work since 0.9.9 only.
    Expect bugs there, and please report them.

BUGS
  Please say which machine or emulator, which program, what you did and
  what you saw. A save (SAVED.000) from just before the problem helps.

LICENCE
  u6e is free software under the GNU General Public License, version 2
  or later: see LICENSE.TXT. Source code:
    https://github.com/slaapliedje/u6e
  Ultima is a trademark of Electronic Arts. This project is not
  affiliated with or endorsed by EA or Origin Systems.
