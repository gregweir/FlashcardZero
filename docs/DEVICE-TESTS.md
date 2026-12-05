# Cardputer Zero test checklist

Record the model (C154, C154-V1 or C155 Lite), OS image, build commit and package SHA-256. Use a spare system card or back up its decks and settings before the power-cut check. Repeat on each available model. On the Lite, first prepare a card with the Zero system image.

## Install and launch

- [ ] Build and test the desktop preview. Compare the deck list, review, summary, settings, tag picker, statistics and card editor at 320×170.
- [ ] Copy the same revision's ARM64 package over SSH and install it on the Zero.

  ```sh
  scp dist/flashcardzero_0.2.1-1_arm64.deb zero:/tmp/
  ssh zero
  sudo apt install /tmp/flashcardzero_0.2.1-1_arm64.deb
  dpkg-query -W flashcardzero
  ```

- [ ] Launch from HOME as the regular Zero user. On a fresh card, verify both starter decks appear with totals of 20 and 48. Check that filtering by the **tone** tag finds eight cards. On a separate test profile with a pre-existing CSV, verify it is left alone and the starters are skipped.
- [ ] Turn Wi-Fi off and unplug Ethernet. Verify the app still opens, reviews both starters and saves settings. Run the editing, audio, statistics and export checks offline. Verify their files appear under the same account's `~/decks/` and `~/.config/flashcardzero/` on the system microSD card.
- [ ] Without holding **Fn**, use **F/X** to select a deck, press **T** for settings, and use **F/X** to select a row and **Z/C** to change it. Open help with **H** and **Fn+H**. Verify that **Esc** closes help first, takes you back to the deck list from Settings, then exits to HOME from the deck list.

## Review and recover

- [ ] Set **New cards per day** to 20 in **T** settings. Open a fresh Morse deck. Grade 10 cards with **3** after revealing them. Check the progress reaches **10 / 20**. Try pressing a grade before reveal and confirm it has no effect.
- [ ] With card 11 still on its question, interrupt power on the spare test card. Unplug USB power first. Use a controlled interruption appropriate for your hardware. Boot and reopen the same deck. Verify the progress and question are the same and the JSON opens. Finish the session and check the summary, accuracy and next due.
- [ ] On a fresh card or test deck, press **1** after reveal. Check that the same answer stays up with **Again saved**. Press **Space** to advance and confirm the missed card comes back after the other available cards. With only one card available, it should reappear as a question as soon as you continue. On a long card, **F/X** should scroll. Press **E** for the summary, then **Esc** to return to review and **Esc** again to return to the deck list. Reopen the deck and confirm the counters resume. At 20 grades or suspensions, confirm the summary appears and later due cards can be reviewed in another session.
- [ ] Grade a new card and confirm the deck list shows one fewer slot left. Reopen the app, return to the same deck and press **B**. Verify the same answer opens, the session count goes back by one, and the deck list again shows the extra new-card slot.
- [ ] Press **S** and then **Esc** and confirm the card remains. Press **S** again and then **Y**. Confirm it is skipped, then use **U** from the deck list to restore it.

## Settings and imported decks

- [ ] Set the daily limit to 3 and reveal to **Enter**. Exit, reopen and check both choices. Confirm Space leaves the question up and that the fourth new card waits until another day, including when switching decks.
- [ ] Copy in this `reversed_test.csv`, press **N**, then **Enter**, and check for a total of three cards.

  ```csv
  # deckname=Reverse test # reversed=1
  Front A,Back A
  Front B,Back B,reversed=0
  ```

- [ ] With new-card slots available, grade **Front A → Back A**, then check **Back A → Front A** arrives with its own grade. **Back B → Front B** should never appear.
- [ ] From the desktop, create and copy a non-UTF-8 CSV and reload. Open its row and check for **Save this file as UTF-8 text.** Then open a valid deck to verify it still works.

  ```sh
  printf 'caf\351,coffee\n' > bad_encoding.csv
  scp bad_encoding.csv zero:~/decks/
  ```

## All-deck review and tags

- [ ] Open the app without using the README. Follow the on-screen **F/X** cue to select a deck and **H** to open actions. Select Settings or Study stats using only **F/X** and **Enter**, then use **Esc** to return.
- [ ] On a fresh test profile, load two decks with at least four cards each. Give some cards in both decks the same tag, give one card a tag found only in the second deck, and leave some rows untagged. Set the daily limit to 3.
- [ ] Press **G**. Check that tags from both decks are available and that **F/X** moves between them. Choose the shared tag with **Enter** and verify all cards come from the highlighted deck and have that tag. Open the tag picker again and try the tag found only in the other deck, then press **R** and check the preview count. Press **Enter** to study. Check that **Esc** returns from the preview to the tag picker, and that All cards includes untagged rows.
- [ ] In a clean profile with the same two decks, press **R** without a tag filter. Check that **Review all** shows separate due and new counts before you press **Enter**. Verify both decks contribute cards and each can use up to three new-card slots. Confirm saved grades remain after returning to the deck list and reopening all-deck review. With enough eligible cards, confirm the summary opens after 20 grades or suspensions. Check separately that **Enter** from the deck list still uses the shared daily limit across single-deck sessions.

## Edit cards on the Zero

- [ ] Highlight a test deck and press **A**. Type a front containing a comma and a back containing double quotes. Use **Backspace** to correct a character, **Enter** to advance to tags, then **Enter** on the final field to save. Verify the new row is quoted correctly in the CSV and the new card appears after reopening the app.
- [ ] Press the visible **I Edit** shortcut in review. Use **Fn+Z/C** to move into the middle of a field, fix a typo and save. Check that the same CSV row changed. Edit it again and press **Esc** from Front. Check that **Esc** at the confirmation keeps your draft, then use **Y** to discard it. Verify the CSV still has the previously saved text. Press **E** to open the summary and **E** again to edit the current card.
- [ ] Open the editor from a generated reverse card and verify the fields are shown in the original CSV order. Press **D** in review, cancel with **Esc**, then repeat and confirm with **Y**. Verify that the row and its generated reverse disappear while surrounding rows and comments remain. Try deleting the last row of a separate test deck and verify that the app remains usable.

## Morse audio, statistics and CSV export

- [ ] Select Morse Characters from the deck list. Check that **P Listen to Morse** is visible and starts one of the eight audio cards directly.
- [ ] Open a test CSV with `# type=morse` and cards with fronts `A`, `CQ` and `73`. Check that the built-in speaker plays the Morse on each question at the default 15 effective words per minute and that **P** replays it. Confirm **Space** or **Enter** still reveals the answer according to Settings. Change Morse speed and verify the timing changes. Repeat with a `morse=1` row in an otherwise unmarked deck and check that its unmarked cards stay silent.
- [ ] From the deck list, open **V** on a fresh profile. Grade one card **Good** and another **Again**, then check that today's activity increases by two, the streak includes today and the deck's accuracy is 50%. Use **B** to undo the Again grade in review and confirm that the statistics reflect one grade and 100% accuracy. Reopen the app and confirm the results persist in `~/.config/flashcardzero/stats.json`. When upgrading a test profile with older progress, verify that its schedule survives and activity begins with grades made in this release.
- [ ] Press **W** from the deck list and check the success message and `~/decks/.stats/export.csv`. Verify the `date,deck,front,grade` header, the saved grade and the absence of the undone grade. Grade another card with a comma or double quote in its front text, export again and verify the CSV opens correctly and replaces the prior export.
