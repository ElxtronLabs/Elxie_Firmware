# Code cards (printable)

- `Elxie_Code_Cards.pdf`: 3 A4 pages. Codes 1-11 (Card Coding), 12 Owl and 13 Turtle player cards (2 pairs), 14 Oops, 15 Clear, the calibration card (white end / black end), and a notes page.
- `make_cards.py`: regenerates the PDF (`pip install playwright && playwright install chromium`, then `python3 tools/cards/make_cards.py`). Test sheet with other sizes: `STRIP_LEN=44.4 DEPTH=20 TEST=1 python3 tools/cards/make_cards.py`.

Strip: 44.4 mm long (6 cells of 7.4 mm, the measured sensor pitch), 20 mm deep, centred on the 54 mm edge. Print on a laser printer at 100 %, matte card. Verified on robot `…FB:C8` on 22 Dec 2026: every card read correctly (the old 43 × 11 mm strip did not). Codes 12-15 are not handled by the robot firmware yet. Details: [docs/firmware/CODE_CARDS.md](../../docs/firmware/CODE_CARDS.md).
