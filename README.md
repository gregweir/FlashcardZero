# FlashcardZero

[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![Platform: Cardputer Zero ARM64](https://img.shields.io/badge/platform-Cardputer%20Zero%20ARM64-234b68.svg)](https://docs.m5stack.com/en/CardputerZero)
[![Latest release](https://img.shields.io/github/v/release/gregweir/FlashcardZero)](https://github.com/gregweir/FlashcardZero/releases/latest)
[![Build and test](https://github.com/gregweir/FlashcardZero/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/gregweir/FlashcardZero/actions/workflows/build.yml)

Copyright (c) 2026 Tartanleaf.com Inc.\
Developed for Tartanleaf.com by Greg Weir VA1GW

Study your own flashcards on the M5Stack Cardputer Zero. Open a deck, try to recall the answer, reveal it and use the number keys to grade yourself. Cards you find difficult come back sooner.

FlashcardZero works offline. Decks, review progress, settings, statistics and exports stay on the Zero's system microSD card. The app makes no network requests and has no accounts, telemetry or cloud sync. It uses the built-in keyboard, display and speaker on C154, C154-V1 and C155 Lite. The Lite needs a microSD card with the Zero system image.

On its first launch with an empty `~/decks/` folder, FlashcardZero adds two decks.

- **Morse Characters** has 40 written Morse cards and eight audio cards. Pick the **tone** tag to study just the audio cards. Upgrading leaves your existing CSV files in place. For dedicated Morse copying drills, look for CWTrainerZero in the Store with share code **CWTZ**.
- **Master your Cardputer** has 20 questions about the keyboard, ports, HOME and Store, with reading pointers to *Cardputer Zero in Practice* on the answers.

## New in 0.2.0

- Review due and new cards from all decks in one session, or narrow a session by tag.
- Add, edit and delete cards on the Zero with the built-in keyboard.
- Hear Morse questions at 600 Hz and change the listening speed in Settings.
- See daily activity, streak and accuracy, and export saved grades as CSV.

## Usability changes in 0.2.1

- The deck list shows how to select a deck and open Help. Help lists actions you can run directly, with the shortcut beside each action.
- Review all shows how many due and new cards are available before you start.
- Select Morse Characters and press **P** to go straight to its audio cards.
- The editor has cursor movement and asks before discarding changes. Review shows the **I** shortcut for editing the current card.

## Use the keyboard

| Screen | Keys |
| --- | --- |
| Deck list | **F/X** to select, **Enter** to study, **H** for actions and shortcuts, **R** to preview Review all, **P** to listen to Morse when shown, **G** to filter by tag, **V** for statistics, **W** to export history, **A** to add a card, **N** for deck import or reload, **T** for settings, **U** to restore suspended cards, **Esc** or **Q** to quit |
| Deck actions | **F/X** to select, **Enter** to choose, or press the displayed shortcut. **H** or **Esc** closes the list |
| Review all preview | **Enter** or **R** to start, **Esc** to go back |
| Tag picker | **F/X** to choose a tag or All cards, **Enter** to review the selected deck, **R** to preview all decks, **Esc** to cancel |
| Review | **Space** or **Enter** to reveal by default. **1** Again, **2** Hard, **3** Good, **4** Easy after reveal. After **1**, press **Space** or **Enter** to continue. **B** undoes the last grade. **S**, then **Y**, suspends a card. **P** plays Morse. **I** edits the current card. **D**, then **Y**, deletes its CSV row. **E** opens the summary, and **Esc** goes back to the deck list |
| Summary | **B** undoes the last grade, **E** or **I** edits the current card when available, **Enter** returns to decks, and **Esc** goes back one screen |
| Card editor | Type directly with the built-in keyboard. **Fn+Z/C** moves the cursor (Left/Right on the desktop). **Backspace** erases the character before it. **Enter** advances through the fields and saves from Tags. **Esc** goes back a field or cancels from Front. If there are changes, **Y** discards them and **Esc** keeps editing |
| Delete confirmation | **Y** deletes the CSV row, **Esc** cancels |
| Statistics | **F/X** scroll the deck accuracy list, **Esc** returns to decks |
| Export confirmation | **Enter** or **Esc** returns to decks |
| Settings | **F/X** to choose a row, **Z/C** to change it, **Enter** to save, **Esc** to cancel |

On the Zero, **F/X/Z/C** act as arrow keys on their own. **F/X** also scroll longer cards. **H** opens keyboard help. **Esc** closes help or goes back one screen. From the deck list, **Esc** exits to HOME. The system arrow shortcuts, **Fn+1** for settings and **Fn+H** for help still work. On the desktop, you can also use the arrow keys and **F1** for settings.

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

Use **A** to add a card to the highlighted deck, **I** to edit the current review card, and **D** then **Y** to delete it. Reversed cards are edited in their original CSV front and back order. Deleting a row also removes any reverse card generated from it. Press **Esc** from the first editor field to cancel before saving. The editor saves one physical line per card and quotes commas and double quotes for you. If a new question and answer pair already appears on another row, the editor asks you to change it.

### Morse audio

Add `# type=morse` before the first card, or add `morse=1` to an individual row's tags.

```csv
# deckname=Morse practice # type=morse
# This header plays the front of every row.
CQ,Calling any station
73,Best regards
```

A Morse question plays automatically when its front contains a supported character, digits, short Latin text or a dot/dash pattern. Press **P** to replay it. **Space** or **Enter** reveals the answer according to your reveal setting. Audio uses a 600 Hz tone. The app keeps CWTrainerZero's 18 WPM character timing and adjusts the spacing. The default is 15 effective WPM, adjustable from 5 to 18 in Settings.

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
| **1 Again** | Lower ease by 0.20. The app saves the grade and leaves the answer visible until you press **Space** or **Enter**. The missed card comes back after other available cards, or immediately if it is the only card left. |
| **2 Hard** | Lower ease by 0.15. Review tomorrow if the previous interval was zero. Otherwise multiply the previous interval by 1.20. |
| **3 Good** | Keep the same ease. Review tomorrow if the previous interval was zero. Otherwise multiply the previous interval by ease. |
| **4 Easy** | Raise ease by 0.15. Review in four days if the previous interval was zero. Otherwise multiply the previous interval by the new ease plus 0.30. |

Ease stays between 1.30 and 3.50. Hard, Good and Easy add at least one day to the previous interval up to the 36,500-day ceiling. The app reviews due cards first, then eligible new cards, then today's Again cards in the order they were graded.

Set the daily new-card limit to 3, 5, 10 or 20 in Settings. When you open one deck with **Enter**, the limit is shared across decks. The deck list shows how many new cards are ready in the selected deck and how many shared slots remain. **R** opens **Review all**, where the configured limit applies separately to each deck. The preview shows how many due and new cards are available in its scope. A card uses one new-card slot on its first grade, even if you choose Again or move its CSV aside afterward. Each deck row shows its total unseen cards.

Use **G** to choose a tag from your decks, then press **Enter** for the highlighted deck or **R** for all decks. Only cards with the selected tag come up. A session allows up to 20 grades or suspensions. Reopen a single deck to resume a paused session. Reopening all-deck review builds another mixed session from the schedules and grades already saved. Mixed sessions have their own action count, so they leave a paused single-deck session's counters in place. Accuracy is the percentage of grades other than Again. Suspended cards stay out of review until restored.

**B** undoes one saved grade in the current deck. It restores the old schedule and session counts and frees the new-card slot if the grade used one today. The answer reopens for grading when the card is eligible. The undo stays available after closing the app, until you use it, grade another card in that deck or suspend a card there.

For a lowercase `.csv` extension, progress lives at `~/decks/.state/<csv-stem>.json`. Files with other capitalizations keep their progress in `~/decks/.state/.variants/`. Settings are at `~/.config/flashcardzero/settings.json`. Each grade writes progress and session counts together. The app syncs a temporary file, renames it over the saved file and syncs the directory before advancing. If power goes out, the last completed save can be reopened. Keep the CSV filename the same to retain its progress. Copy your CSV files and their matching JSON files if you want a backup.

## Statistics and export

Press **V** from the deck list for a 30-day activity chart, your current study streak and per-deck accuracy. The streak counts consecutive days with grades through today or yesterday. History starts with grades made in version 0.2. Undo removes the corresponding grade from the chart and from future exports. Statistics are rebuilt from the saved grade events and recorded atomically in `~/.config/flashcardzero/stats.json`.

Press **W** from the deck list to export `date,deck,front,grade` to `~/decks/.stats/export.csv`. Grades use the review keys **1–4**. The app confirms when the export is ready. Each new export atomically replaces the previous copy. You can copy the file off the Zero the same way as a deck CSV.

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

Download the ARM64 package and checksum from the [latest release](https://github.com/gregweir/FlashcardZero/releases/latest), or build it above. Install `flashcardzero_0.2.1-1_arm64.deb` on the Zero, open FlashcardZero from HOME and run the [physical test checklist](docs/DEVICE-TESTS.md). The [desktop-to-device workflow](https://www.tartanleaf.com/cardputer-zero-app-development/) explains what to check at each stage.

The root `app-builder.json` supplies AppBuilder's discovery and Store metadata. Use the CMake package above or the package artifact from this repository's Actions workflow for installation and Store review. The upstream generic AppBuilder workflow can compile through the SCons entry point, but its legacy generic package adds a system service and uses the upstream maintainer.

[Store listing draft](docs/STORE.md) · [MIT licence](LICENSE)
