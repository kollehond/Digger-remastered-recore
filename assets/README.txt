DIGGER (XBOX 360) - ART ASSETS
=============================

Everything you see on screen except the game logic is stored here as ordinary PNG
files. Edit them with any image editor, drop them back in, and restart the game.
Nothing needs compiling.

GAMEPLAY CAN NOT BE CHANGED BY ART. The game keeps its original low-resolution
picture privately for collisions, digging and everything else it needs to "see".
The PNGs only change how things LOOK. Make a sprite any shape you like - hitboxes
stay exactly as the original.

If a file is missing, or is not a usable PNG, the game quietly uses its built-in
original art for that one image. So you can replace just a few files, or none.
Look at assets_log.txt (written here at start-up) to see what was loaded.

FOLDERS
-------
  sprites/digger1/   player 1: every walking, digging and dead frame
  sprites/digger2/   player 2 (the green Digger)
  sprites/graves/    gravestones
  sprites/bags/      money bags and spilled gold
  sprites/nobbin/    Nobbins          sprites/hobbin/   Hobbins
  sprites/bonus/     the cherry bonus
  sprites/fireball_a/ fireballs and explosions (shared by both players)
  sprites/fireball_b/ second set of fireball frames
  sprites/tiles/     the eight dirt textures (one per level theme)
  sprites/tunnel/    the shapes cut out of the dirt as you dig (see below)
  sprites/hud/       emerald, and the lives icons
  sprites/misc/      the empty-Digger erase shape
  font/default/      letters, digits and a few symbols, original colours
  font/green/ red/ yellow/   the same glyphs in the three text colours
  title/title.png    the title screen

FILE NAMES
----------
Sprite files are numbered with the game's own sprite number, e.g.
sprites/bags/062_sbag.png. Keep the name exactly as it is. A few sprites share the
same picture in the original (graves 57-61 reuse 26-30, a second set of fireballs
reuses the first), so those have only one file.

Letters: font/<colour>/A.png ... Z.png, 0.png ... 9.png, space.png, dot.png,
colon.png, underscore.png. Lower-case text uses the capital letters.

PICTURE SIZES
-------------
The game's picture is 640 x 400 "original pixels" (Digger's own 320 x 200 pixels,
each doubled). The Scale setting (config.ini) is how many screen pixels make one
original pixel. These files are drawn for Scale=2. Sizes in pixels at Scale=2:

  misc         sprites 0          1 file(s)   64x60
  digger1      sprites 1-25      25 file(s)   64x60
  graves       sprites 26-30      5 file(s)   64x60
  digger2      sprites 32-56     25 file(s)   64x60
  bags         sprites 62-68      7 file(s)   64x60
  nobbin       sprites 69-72      4 file(s)   64x60
  hobbin       sprites 73-80      8 file(s)   64x60
  bonus        sprites 81         1 file(s)   64x60
  fireball_a   sprites 82-87      6 file(s)   32x32
  tiles        sprites 94-101     8 file(s)   80x16
  tunnel       sprites 102-107    6 file(s)   32x72, 96x24, 96x32
  hud          sprites 108-113    6 file(s)   64x40, 64x48
  fireball_b   sprites 114-119    6 file(s)   32x32

  font/*/            48x48 each          title/title.png   1280x800 (opaque)
  tunnel sprites: 102 and 104 are 32x72, 103/105/106 are 96x24, 107 is 96x32.

For another Scale, multiply by Scale/2 (Scale=4 doubles every size).
Any size is accepted: the game resizes your PNG to fit (smoothly), so you can supply
sharper art than the Scale needs. Keep the same proportions or it will be stretched.
Each sprite is drawn with its top-left corner at the same spot as the original, so
keep the art inside its frame in the same place as the old picture.

TRANSPARENCY
------------
Use PNG transparency: clear pixels show whatever is behind the sprite (dirt, tunnel).
Partly see-through pixels blend smoothly, so you can have soft, anti-aliased edges
and shadows. All PNG colour types and bit depths work, with one exception:
INTERLACED PNGs are not supported - save with interlacing off. Images larger than
16 megapixels are refused.

SPECIAL FILES
-------------
  tunnel/   These are not pictures but the shape that gets cut out of the dirt. They
            are drawn BLACK through the picture's transparency. Leave them black; edit
            the outline (the opaque part) if you want smoother tunnel edges.
  tiles/    Repeated side by side to cover the dirt, so the left/right (and top/bottom)
            edges should match up or you will see seams.
  font/     Each glyph fills a 48x48 box that is wiped to black first, then your glyph is
            drawn over it. Clear pixels show black.
            The game picks a colour by name: default, green, red, yellow. The menus use
            green and yellow; scores and titles use all four.
  hobbin/080_lhobbind.png  The original data for this one frame is one row short; the
            default PNG is the tidied-up version (the last row is blank).

FLASHING
--------
During the bonus mode and when you lose a life the original game flips its palette.
The PNG version reproduces this on your art: dim colours brighten and bright colours
lift for the "intensity" flash, and the colour channels rotate for the high-score
screen flash. On the original colours it is identical to the old game; on new colours
it is a close match in spirit.

CONFIG.INI
----------
  Enabled=1   1 = use these PNGs, 0 = the original low-resolution art
  Scale=2     1 to 4. Higher means a bigger internal picture (sharper, but slower
              and uses more memory). The default art is drawn for 2; at 3 or 4 it is
              enlarged smoothly until you supply sharper art (see below).
  Filter=1    1 = smooth when the picture is scaled to your TV, 0 = sharp pixels
  Preload=1   1 = load everything at start-up (about a second or two longer to
              start, then no pauses), 0 = load each image the first time it is needed
Do not leave blank lines between the settings, and keep comment lines short.

MAKING SHARPER ART
------------------
The default PNGs are the original pixel art enlarged exactly (no new detail). To
start from a bigger canvas, re-export at a higher scale on a PC with Python and
Pillow (pip install pillow), from the project folder:

    python3 tools/export_assets.py --scale 4 --out assets4

Paint over the files in assets4 at your new resolution, copy them over this folder, and
set Scale=4 in config.ini. Larger Scale needs more memory and time per frame.

Graphics in CGA mode (the 4-colour option) always use the original art; the PNGs
are for the normal 16-colour mode.

TROUBLESHOOTING
---------------
  * Nothing changed:    open assets_log.txt. It lists the asset folder it looked in and
                        how many images came from PNG files and how many were built-in.
  * One image reverts:  assets_log.txt names the file that could not be read and why.
  * Everything built-in: the folder is probably in the wrong place. It must be
                        <game folder>/assets/ (for example uda:/digger/assets/).
  * Too slow or out of memory: lower Scale (1 gives the original resolution).

LICENSE
-------
The PNGs exported from the game are derived from Digger Remastered's graphics and are
covered by the same GPL terms as the program (see COPYING in the project). Art you
paint yourself is yours; if you share it with the game, say how you license it.
