# SD card layout

Use a microSD card formatted as **FAT32**. Put the folders in the **root** of the card, not inside another folder.

```text
SD card
├── azan/
│   └── azan.mp3          <- the azan sound, played at every prayer (you provide it)
├── surahs/
│   ├── 001.mp3           <- optional: Quran surahs 001 to 114 (you provide them)
│   └── ...
└── israr/
    ├── titles.txt        <- one title per line, in the same order as the files
    ├── 001.mp3           <- lecture files, numbered 001, 002, ...
    └── ...
```

Notes:

- **Audio is not included in this repository.** Use only audio you are allowed to use.
- If a surah file is missing from the SD card, the player streams it over Wi-Fi.
- The `/azan` folder also holds the cached prayer times, saved as `pt-YYYY-MM.json`. The player creates these files itself.
- The lectures folder is named `israr` in this version of the code. You can rename the folder, the menu item and the path in `QuranPlayer.ino` if you use other lectures.
- `titles.txt` is plain text with one title per line, for example `001-AL-FATIHAH`.
