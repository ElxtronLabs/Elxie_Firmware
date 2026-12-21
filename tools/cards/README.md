# Code cards (printable)

- `Elxie_Code_Cards.pdf`: 3 A4 pages. Codes 1-11 (Card Coding), 12 Owl and 13 Turtle player cards (2 pairs), 14 Oops, 15 Clear, the combined calibration card, and a notes page.
- `make_cards.py`: regenerates the PDF and `cards.html` next to it (`pip install playwright && playwright install chromium`, then `python3 tools/cards/make_cards.py`).

Strip: 43 mm long, 6 cells of 7.17 mm, 11 mm deep, centred on the 54 mm edge. Change `STRIP_LEN` in the script if the slot changes. Codes 12-15 are not handled by the robot firmware yet. Details: [docs/firmware/CODE_CARDS.md](../../docs/firmware/CODE_CARDS.md).
