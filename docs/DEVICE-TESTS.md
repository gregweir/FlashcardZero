# Cardputer Zero test checklist

Record the model (C154, C154-V1 or C155 Lite), OS image, build commit and package SHA-256. Use a spare system card or back up its decks and settings before the power-cut check. Repeat on each available model. On the Lite, first prepare a card with the Zero system image.

## Install and launch

- [ ] Build and test the desktop preview. Compare the deck list, review, summary and settings at 320×170.
- [ ] Copy the same revision's ARM64 package over SSH and install it on the Zero.

  ```sh
  scp dist/flashcardzero_0.1.0-1_arm64.deb zero:/tmp/
  ssh zero
  sudo apt install /tmp/flashcardzero_0.1.0-1_arm64.deb
  dpkg-query -W flashcardzero
  ```

- [ ] Launch from HOME as the regular Zero user. On a fresh card, verify both starter decks appear with totals of 20 and 40. On a separate fresh test profile with a pre-existing CSV, verify it is left alone and the starters are skipped.
- [ ] Turn Wi-Fi off and unplug Ethernet. Verify the app still opens, reviews both starters and saves settings. Check that the files appear in the same account's `~/decks/` and `~/.config/flashcardzero/`.
- [ ] Navigate using **Fn+F/X/Z/C**, toggle the keyboard overlay with **Fn+H**, then hold **Esc** and check that HOME returns.

## Review and recover

- [ ] Set **New cards per day** to 20 in **Fn+1** settings. Open a fresh Morse deck. Grade 10 cards with **3** after revealing them. Check the progress reaches **10 / 20**. Try pressing a grade before reveal and confirm it has no effect.
- [ ] With card 11 still on its question, interrupt power on the spare test card. Unplug USB power first. Use a controlled interruption appropriate for your hardware. Boot and reopen the same deck. Verify the progress and question are the same and the JSON opens. Finish the session and check the summary, accuracy and next due.
- [ ] On a fresh card or test deck, press **1** after reveal. Confirm it comes back after the other available cards. Use **X** during a session, reopen the deck and confirm the counters resume. At 20 grades or suspensions, confirm the summary appears and later due cards can be reviewed in another session.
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
