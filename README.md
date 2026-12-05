# FlashcardZero

[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![Platform: Cardputer Zero ARM64](https://img.shields.io/badge/platform-Cardputer%20Zero%20ARM64-234b68.svg)](https://docs.m5stack.com/en/CardputerZero)
[![Build and test](https://github.com/gregweir/FlashcardZero/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/gregweir/FlashcardZero/actions/workflows/build.yml)

Copyright (c) 2026 Tartanleaf.com Inc.\
Developed for Tartanleaf.com by Greg Weir VA1GW

Study your own flashcards on the M5Stack Cardputer Zero. Open a deck, try to recall the answer, reveal it and use the number keys to grade yourself. Cards you find difficult come back sooner.

FlashcardZero works offline. Decks, review progress and settings stay on the Zero's system microSD card. The app makes no network requests and has no accounts, telemetry or cloud sync. It uses the built-in keyboard and display on C154, C154-V1 and C155 Lite. The Lite needs a microSD card with the Zero system image.

On its first launch with an empty `~/decks/` folder, FlashcardZero adds two decks.

- **Morse Characters** has 40 letters, digits and punctuation marks. To practise copying Morse by ear, look for CWTrainerZero in the Store with share code **CWTZ**.
- **Master your Cardputer** has 20 questions about the keyboard, ports, HOME and Store, with reading pointers to *Cardputer Zero in Practice* on the answers.

## Use the keyboard

| Screen | Keys |
| --- | --- |
| Deck list | **Up/Down** to select, **Enter** to open, **N** to see how to add decks, **Fn+1** for settings, **U** to restore suspended cards, **Q** to quit |
| Review | **Space** or **Enter** to reveal by default, **1** Again, **2** Hard, **3** Good, **4** Easy after reveal. **S**, then **Y**, to suspend. **X** to end the session and see the summary |
| Summary | **Enter** to return to decks |
| Settings | **Up/Down** to choose a row, **Left/Right** to change it, **Enter** to save, **Esc** to cancel |

On the Zero, **Fn+F/X/Z/C** are the arrow keys. **Fn+H** toggles the help overlay, and holding **Esc** returns to HOME. On the desktop, use the arrow keys, **F1** for settings and **H** for help. Use **Up/Down** to read longer cards.

## Make a deck

Save a plain UTF-8 file with a `.csv` extension. Write one card per line as `front,back[,tags]`. The first two fields are required. A comma inside a field needs double quotes around the field. To include a double quote inside a quoted field, type it twice. Blank lines and lines starting with `#` are ignored. Put the optional metadata on the first line as shown below or on separate comment lines before the first card. The display name otherwise comes from the filename.

```csv
# deckname=Quick French # reversed=1
Bonjour,Hello,greetings
"Ça va, Marie?","How are you, Marie?",greetings
Merci,Thank you,courtesy
Au revoir,Goodbye,greetings
"Parlez-vous français?","Do you speak French?",phrases;reversed=0
```

With `reversed=1`, both directions have their own schedule. The example makes nine cards from five rows. Separate multiple tags with semicolons. Use `reversed=0` or `reversed=1` as a tag to override the deck setting on a row. Matching question-and-answer pairs share one schedule. Changing a question or answer creates a new card. Changing the tags, display name or row order keeps its existing schedule.

Save each side on one physical line. The reader accepts LF or CRLF and an optional UTF-8 byte-order mark. The bundled fonts cover common European, Chinese, Japanese and Korean characters. A deck can be up to 2 MiB with up to 4,096 bytes on either side of a card. If a deck has an encoding or CSV error, open its row for details. Correct the file on your computer, then press **N** and **Enter** to reload the deck list.

## Copy a deck over SSH

Set up SSH on the Zero and use its login account. From your computer, with `zero` configured as an SSH host name or alias, run the following commands.

```sh
ssh zero 'mkdir -p ~/decks'
scp deck.csv zero:~/decks/
```

In FlashcardZero, press **N** and then **Enter** to reload the list. SSH is a transfer you initiate from your computer. FlashcardZero never opens a network connection. [Set up SSH on your Zero](https://www.tartanleaf.com/cardputer-zero-ssh/).

## How scheduling works

This is an SM-2-style scheduler with four grades and whole-day intervals. Dates follow the Zero's local clock. Each card starts with an ease factor of 2.50. The app stores it as an integer percentage and rounds new intervals to the nearest day.

| Grade | Schedule |
| --- | --- |
| **1 Again** | Lower ease by 0.20. The card stays due today and comes back after other available cards. |
| **2 Hard** | Lower ease by 0.15. Review tomorrow if the previous interval was zero. Otherwise multiply the previous interval by 1.20. |
| **3 Good** | Keep the same ease. Review tomorrow if the previous interval was zero. Otherwise multiply the previous interval by ease. |
| **4 Easy** | Raise ease by 0.15. Review in four days if the previous interval was zero. Otherwise multiply the previous interval by the new ease plus 0.30. |

Ease stays between 1.30 and 3.50. Hard, Good and Easy add at least one day to the previous interval up to the 36,500-day ceiling. The app reviews due cards first, then eligible new cards, then today's Again cards in the order they were graded.

The daily limit is shared across decks. A card uses one new-card slot on its first grade, even if you choose Again or move its CSV aside afterward. Set the limit to 3, 5, 10 or 20 in Settings. The deck list shows all unseen cards, including those past today's limit. A session allows up to 20 grades or suspensions. Ending it early lets you resume by opening the same deck. If there are cards left after the cap, open the deck to start another session. Accuracy is the percentage of grades other than Again. Suspended cards stay out of review until restored.

For a lowercase `.csv` extension, progress lives at `~/decks/.state/<csv-stem>.json`. Files with other capitalizations keep their progress in `~/decks/.state/.variants/`. Settings are at `~/.config/flashcardzero/settings.json`. Each grade writes progress and session counts together. The app syncs a temporary file, renames it over the saved file and syncs the directory before advancing. If power goes out, the last completed save can be reopened. Keep the CSV filename the same to retain its progress. Copy your CSV files and their matching JSON files if you want a backup.

## Build and test

FlashcardZero is a C++17 app based on the official [M5Stack Cardputer Zero Template](https://github.com/CardputerZero/Template/tree/477fa6d217b683e3084c361a757f03dc8ca9f753). Build dependencies download during configuration. The installed app needs no downloads.

### Desktop preview first

On Debian or Ubuntu, install `build-essential cmake git libsdl2-dev`, then build and run the tests.

```sh
cmake -S . -B build/desktop -DCMAKE_BUILD_TYPE=Release
cmake --build build/desktop --parallel
ctest --test-dir build/desktop --output-on-failure
```

Run the preview with a fresh temporary home to keep its decks and settings separate from your own.

```sh
preview_home=$(mktemp -d)
HOME="$preview_home" ./build/desktop/flashcardzero
```

### Build the ARM64 package

Install `gcc-aarch64-linux-gnu g++-aarch64-linux-gnu dpkg-dev` in addition to CMake, Git and the build tools. The toolchain downloads M5Stack's Cardputer Zero BSP on first use. To use an existing copy, add `-DCM0_SDK_ROOT=/path/to/sdk_bsp-src`.

```sh
cmake -S . -B build/arm64 -DUSE_DESKTOP=OFF -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/cp0-aarch64-linux-gnu.cmake
cmake --build build/arm64 --parallel
cpack --config build/arm64/CPackConfig.cmake -B dist
```

Install `dist/flashcardzero_0.1.0-1_arm64.deb` on the Zero, open FlashcardZero from HOME and run the [physical test checklist](docs/DEVICE-TESTS.md). The [desktop-to-device workflow](https://www.tartanleaf.com/cardputer-zero-app-development/) explains what to check at each stage.

The root `app-builder.json` supplies AppBuilder's discovery and Store metadata. Use the CMake package above or the package artifact from this repository's Actions workflow for installation and Store review. The upstream generic AppBuilder workflow can compile through the SCons entry point, but its legacy generic package adds a system service and uses the upstream maintainer.

[Store listing draft](docs/STORE.md) · [MIT licence](LICENSE)

Developed for Tartanleaf.com by Greg Weir VA1GW.
