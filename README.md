# OCR Capture (`ocrcap`)

`ocrcap` is a standalone GTK3-based screenshot utility for Linux that allows you to select a region of your screen and automatically copy any text in that region to the clipboard using Tesseract OCR.  

It is designed to work in desktop environments like XFCE, providing a quick way to extract text from images without saving files manually.

---

## Features

- Select a region on screen with a crosshair cursor.
- Perform OCR on the selected region using Tesseract.
- Automatically copy recognized text to the system clipboard.
- Full-screen overlay with semi-transparent selection rectangle.
- Lightweight and standalone; does not interfere with other screenshot tools.

---

## Requirements

- Linux (tested on Gentoo/XFCE4, should work on other distros with GTK3)
- GTK3 development libraries
- Leptonica
- Tesseract OCR
- GCC (or any C compiler compatible with GTK3/Tesseract)

### Gentoo example:
sudo emerge media-gfx/tesseract media-libs/leptonica dev-libs/gtk+3
Building

Clone or download the repository:
git clone <your-repo-url>
cd ocrcap

Compile with:
gcc main.c -o ocrcap $(pkg-config --cflags --libs gtk+-3.0 lept tesseract) -lm

Alternatively, use the provided Makefile:
make
Installation

(Optional) Move the binary to a directory in your $PATH:
sudo cp ocrcap /usr/local/bin/
sudo chmod +x /usr/local/bin/ocrcap

##Usage

Run the program:
ocrcap
A full-screen overlay will appear.

Click and drag to select the region containing text.

Release the mouse button to capture the region.

Recognized text will be automatically copied to your clipboard.

##XFCE4 Integration
You can bind ocrcap to a keyboard shortcut:

Open Settings Manager → Keyboard → Application Shortcuts.

Click Add, then enter /usr/local/bin/ocrcap as the command.

Press your desired key combination (e.g., Ctrl+PrtScr).

Now you can invoke OCR capture anywhere in XFCE with a single shortcut.

Debugging
Output of recognized text will be printed to stdout for debugging:

=== OCR Output Start ===
Detected text here
=== OCR Output End ===

Ensure Tesseract is installed and working:
tesseract ~/Pictures/test.png stdout

License
This project is licensed under the GNU General Public License v2 or later. See LICENSE for details.

OCRCAP was created by BigSlimThic, a hopelessly broke digital low-life who somehow grew up somewhere between Philadelphia and probably South East Asia, surviving on instant noodles and bad Wi-Fi. Rumor has it he has a smoking hot girlfriend, unless she left him for a guy with a real job. Against all odds, he somehow managed to survive the apocalypse of homelessness, poverty, and questionable life choices to create this AI.

Donate to BigSlimThic: Help fund his lifelong quest to buy an ergonomic chair, 
a better Wi-Fi router, and possibly a vacation somewhere that isn't just his imagination.

BTC: 3GtCgHhMP7NTxsdNjcDs7TUNSBK6EXoAzz

ETH: 0x5f1ed610a96c648478a775644c9244bf4e78631e