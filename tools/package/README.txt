Card Fighters 2 for PC (cf2)
============================

A native PC version of "SNK vs. Capcom: Card Fighters 2 Expand Edition" (Neo Geo
Pocket Color, SNK, 2001), with English and Korean translations, an upscaling renderer,
gamepad support and an in-game settings menu.

This package holds the program only. It contains none of the game's graphics, text,
music or sound: cf2 reads them from your own cartridge image (ROM) when it runs.

Project page and source: https://github.com/cthedark/svc-cf2-decomp


What you need
-------------

Your own ROM of the Japanese release:

    SNK vs. Capcom - Card Fighters 2 - Expand Edition (Japan)
    a .ngc file of 2,097,152 bytes, CRC32 CCBCFDA7,
    SHA-1 2c4fc8594f8ba2bf39e62fe8bcb79fc2df5a83b6

No BIOS is needed. Any other ROM (another region, a patched or translated one) is
refused: cf2 checks the game's code bytes before it starts.


Starting
--------

Windows   Open the bin folder and run cf2.exe.

macOS     The program is not signed, so macOS blocks it at first. In Terminal, in
          this folder:
              xattr -dr com.apple.quarantine .
              ./bin/cf2
          (Apple silicon Macs.)

Linux     ./bin/cf2   (x86-64 or arm64; a distribution as new as Ubuntu 24.04)

The first time, drop your .ngc file on the window, or press O to choose it. cf2
remembers it, so later it starts the game straight away.


Playing
-------

    Console      Keyboard       Gamepad
    D-pad        arrow keys     d-pad or left stick
    A            Z              A / bottom face button
    B            X              B / right face button
    Option       Enter          Start
    Menu         F1 or Esc      Back / Guide

The menu (F1) sets the language (Japanese, English, Korean), the window size and
filter, a CRT, LCD or scanline shader, fullscreen, volume and the key and gamepad
bindings. Saves are written to your user folder (the menu's "Open the save folder"
shows where).

Everything else: share/doc/cf2/playing.md. The bundled shaders and their licences
are in share/cf2/third_party/shaders/.
