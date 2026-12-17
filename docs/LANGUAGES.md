# The screen in other languages

Every word the pages show comes from one table: English is built in, and a
translation file on the SD card can replace any part of it. This is the
groundwork. There is no translation yet, and the built-in fonts have Latin
letters only (see [Fonts](#fonts)), so for now a translation can only use
the characters those fonts have.

## The file

`\IC-705\LANG.TXT` on the card is read once, at start. The card can hold
one language at a time. This place is temporary: its name is set in one
spot, `src/fs/sd_paths.h`, with the card's other names
(`docs/SD_LAYOUT.md`). It is meant to become `\SHACKBOX\LANG\<code>.TXT`,
with a choice in SET.

The file is UTF-8 text with one `KEY=text` entry per line:

```
# Japanese (comments start with #)
LANG_NAME=日本語
MENU_TILE_SET=設定
MENU_NOT_YET=%s: 未対応
```

- **Keys:** `A`–`Z`, `0`–`9` and `_`, at most 40 characters. They are the
  keys in `src/ui/lang/en.txt`.
- **Text:** everything after the `=`, spaces included.
  - `\n` is a new line and `\\` is a backslash. No other escapes are
    allowed, and no control characters.
- **Format codes** (`%d`, `%s`, `%lu`, ...): keep the same ones in the same
  order. Flags and widths may change: `%5d` for `%d` is fine.
- **Empty text:** `KEY=` shows the English.
- **Line ends and size:** CR LF or LF, and an optional byte-order mark. A
  line may be at most 480 bytes, and the whole file at most 256 KB.
- **Room:** a translation may have up to 40 KB of text (`LANG_ARENA`
  in `src/ui/lang.h`, each string's bytes plus one). The English is about
  18 KB key by key, and Japanese runs about 1.3 to 1.8 times that.
- **Memory:** with no file, none. With one, the radio reads it twice:
  first to count what it needs, then into heap memory of just that size,
  which it keeps. That is 2 bytes a string (about 2.3 KB) plus the
  translated text (`LANG_MEM` in `lang.h`; the log's I line gives the
  figure). About 3 KB more is borrowed while it reads, then given back.
  No room in the heap: English, and a W line.

## How to translate

```
python3 tools/lang.py en LANG.TXT      # every key with its English: the start
# ... change the text after each =, keep the keys ...
python3 tools/lang.py check LANG.TXT   # what the radio will take, line by line
```

`check` applies the radio's rules. It lists every line the radio would
skip and why: an unknown key, a duplicate, different format codes, bad
UTF-8, a line too long, or no room left. It also lists the keys still in
English, and says whether the radio would use the file at all. Copy the
file to `\IC-705\LANG.TXT` and restart the radio.

## What happens when something is wrong

The radio never stops over a bad file. Whatever it cannot use shows in
English, and the log says why in one line (the console's `log`, tag
`lang`).

| The file | Shown | Log |
|---|---|---|
| none | English | nothing |
| good | the translation; English for keys it leaves out | `I lang LANG.TXT: <LANG_NAME>, N strings in B bytes` |
| some bad lines | the good lines; English for the bad ones | `W lang ... N strings in B bytes; M lines skipped (English for them), the first: line L: why` |
| a NUL byte, not text, empty, over 256 KB, more bad lines than good, no good line, no room in the heap, or a card error | English, all of it | `W lang LANG.TXT: not used, English shown: why` |

A line is bad if:

- its key is unknown or too long;
- it repeats a key (the first one is kept);
- it is not UTF-8, or it has a control character or an unknown escape;
- its format codes differ from the English;
- it is too long, or the 40 KB of text is full.

The translation is loaded before `LAYOUT.JSN`. If one is taken and there
is no layout file, the main screen is built again. Other pages are built
when they open, so they use it as well.

## For developers

- Add a string to `src/ui/lang/en.txt` (`PREFIX_KEY=English`) and run
  `python3 tools/lang.py gen`. This rewrites `src/ui/str_id.h` and
  `src/ui/str_en.c`; commit both.
- In code, write `tr(STR_PREFIX_KEY)`. gcc checks a `tr()` used as a printf
  format against the English text, just as it checks a literal.
- In a `static const` table, keep `uint16_t` ids (`STR_...`, with `0` for
  a gap) and show them with `tr_id()`.
- Only the gui task calls `tr()`. The English stays in the program; it is
  not copied into RAM.
- **Tests:**
  - `make -C src test` runs `tests/test_lang.c` (the table, fallback,
    format codes, UTF-8, the reader, a full arena, and a fuzz of 3000
    random or spoilt files fed whole and in pieces, each counted and then
    read into memory of exactly the size counted),
    `tests/test_lang_card.c` (the card: no file takes no memory, a file
    one block of its size, and no memory or a card error gives English
    with nothing kept) and `tools/test_lang.py`. It also checks that
    `str_id.h` and `str_en.c` are current.
  - `sim/lang/` holds a test translation, in a made-up ASCII language with
    two bad lines:

    ```
    src/build/sim/shackbox-sim -c sim/lang/card -o OUT sim/lang/lang.txt
    ```

    Its words show on the main screen, the MODE popup and MENU.

**Left in English on purpose:**

- mode and band names (USB, FT8, 40M);
- units and figures (MHz, dB, km, °);
- meter symbols (Po, SWR, ALC);
- the arrows and the keyboards' letters;
- the console and log text;
- the layout file's names, and what the layout loader reports.

**Not yet moved into the table:** messages from code outside the pages.
These are PICTURE's capture notes (`pic.c`), POTA's card notes
(`pota_card.c`: what was written, or why not), instant replay's notes
(`replay.c`), the region report
(`radio_region.c`), the debug screen (`main.c`) and `HEAP_NO_ROOM`.

## Fonts

The pages use their own fonts (`src/ui/fonts/`, made by `tools/mkfont.py`
from Atkinson Hyperlegible, SIL OFL), as 4-bit bitmaps:

- **Faces and sizes:** semi 10/12/14, bold 16/18/28, plus the frequency
  digits at 36 and 60. semi 14, semi 12 and bold 16 do most of the work.
- **Characters:** printable ASCII plus `° ± · ← → ▲ ▼ ◀ ▶`, about 104
  glyphs each.
- **No fallback:** a character outside that set draws nothing (LVGL
  leaves a gap).

Text is UTF-8 throughout (`LV_TXT_ENC` UTF-8), so only the glyphs are
missing. There is no CJK font in this change.

What Japanese would cost:

| | |
|---|---|
| a CJK glyph, 4 bpp | about 106 bytes at 14 px and 136 at 16 px (bitmap plus its 8-byte entry), against 28–38 for a Latin one |
| all of JIS level 1 plus kana (about 3150 glyphs) | about 335 KB at 14 px and 430 KB at 16 px, **per size** |
| only the characters a translation uses (likely 600–900 kanji and kana for these 1178 strings) | about 65–95 KB per size at 14 px |

`APP.BIN` is loaded whole into RAM, so a built-in font costs RAM as well as
card space. `LV_MEM_SIZE` is 256 KB and the FreeRTOS heap is 576 KB.

The likely way forward:

- Make a subset font per translation, holding only the characters its
  file uses. `tools/mkfont.py` could take the file's characters, with an
  OFL CJK face such as Noto Sans JP.
- Use it for 2–3 sizes, not all 8.
- Attach it as `.fallback` to the `ui_font_*` fonts, so the Latin text
  stays as it is.
- Ship it on the card beside the translation, and load it at start into
  the heap with `lv_binfont_create`. LVGL's loader is already compiled in,
  but it needs an `lv_fs` driver over `fs/fat.c`, or `LV_USE_FS_MEMFS`
  and a buffer; neither exists now.
- LVGL's `lv_font_simsun_*_cjk` fonts are compiled but unused. They are
  1000 Chinese characters with no kana, so they are not an answer for
  Japanese.

Two more limits:

- Labels sized for English (keys, tiles, columns) may be too narrow for
  other text; a translation should be checked in the simulator.
- Vertical text and right-to-left scripts are not handled.
