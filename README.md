# Chameleon Sounds

Part of Chameleon Tweaks: everyday apps and settings for openSUSE.

A minimalist sound library browser for KDE Plasma. Point it at the folders with
your sound effects and music; it finds every sound by its name, its folders and
the metadata inside the file, shows a compact waveform for each, and plays it as
you move through the list. Drag a sound straight into your video editor, DAW or
a folder.

Each category gets its own colour: a stripe, a chip and a waveform that fades
between two shades of it, so a long list is easy to scan. The colours follow
your light or dark colour scheme.

Built with Qt 6 and Kirigami, so it looks and behaves like the rest of Plasma,
and it shows up in the panel's media controls (MPRIS), on the lock screen and
on your media keys.

## What it searches

For each sound, in this order:

1. **Library metadata files**: the "Metadata Import" CSV files many sound
   libraries ship next to their files (Soundminer columns: Filename, Keywords,
   Description, Category, SubCategory, CatID, Library…). They apply to the
   files in their folder and the folders inside it.
2. **Embedded metadata**: ID3 and RIFF INFO tags, broadcast-wave (bext)
   descriptions, iXML (including the USER fields sound library tools write:
   CATEGORY, SUBCATEGORY, CATID, KEYWORDS, LIBRARY), Adobe XMP, and the acid
   chunk's root note and loop tempo. FLAC, MP3, Ogg, Opus, AIFF and M4A tags
   are read with TagLib.
3. **UCS file names**: `CatID_FXName_CreatorID_SourceID`, for example
   `AMBFarm_Day Ambience Farm Loop 01_Ocular_The Provence`. A CatID's category
   name is filled in from any file or metadata file that spells it out.
4. **Names and folders**: "120 BPM", "Key Fmin", "A Minor", a trailing "_C",
   and the folder names (vendor and pack).

Search words match the start of words in any of these. `-word` leaves out
sounds with that word: `impact -metal`. Filters narrow by length, channels and
format; the sidebar narrows to a library folder, vendor or pack.

The files are only read, never changed. Zip archives aren't searched: the scan
tells you how many there are, so you can unzip the ones you want.

## Keys

| Key | Does |
| --- | --- |
| Up, Down, Page Up, Page Down | Move through the list (and play, if "Play sounds when selected" is on) |
| Space | Play or pause |
| Enter | Play from the start |
| Left, Right | Skip back or ahead 2 seconds |
| Ctrl+F | Search |
| Ctrl+I | Details of the selected sound |
| Typing in the list | Goes to the search field |

## Where things are kept

- The index: `~/.local/share/chameleon-sounds/library.db` (SQLite with
  full-text search). It's updated when the app starts and with Scan Again;
  only new and changed files are read again.
- Waveforms: `~/.cache/chameleon-sounds/waveforms/`. For WAV files only short
  stretches spread over the file are read, so long recordings on a network
  drive load quickly.
- Settings: `~/.config/Gumshoe.Tech/Chameleon Sounds.conf`.

## Command line

```bash
chameleon-sounds --add-folder ~/Sounds   # add a library folder
chameleon-sounds --scan                  # update the index without a window
```

## Build

```bash
cmake -B build -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build
```

Needs Qt 6 (Quick, Multimedia, Sql, DBus), KDE Frameworks 6 (Kirigami, KIO) and
TagLib. On openSUSE: `kf6-kirigami-devel qt6-multimedia-devel qt6-sql-devel
libtag-devel kf6-kio-devel kf6-extra-cmake-modules`.

Chameleon Sounds is not an official openSUSE or KDE product.

## License

MIT
