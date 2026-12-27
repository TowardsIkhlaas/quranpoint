# QuranPoint

A pocket mushaf for the Xteink X3 e-reader. It is a flavor of
[CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader), and still reads your other books.

- The Madinah mushaf page by page, in portrait or in larger text in landscape
- Word by word and verse translations
- Tags, bookmarks, reading markers, khatmah and memorization mode
- Salah times on the home and sleep screens
- Morning and evening adhkar at the right time of day

## Install

1. Download `quranpoint-<version>-x3.bin` from the [releases](https://github.com/TowardsIkhlaas/quranpoint/releases).
2. Copy it to the SD card.
3. On the X3, open Settings, then the SD card firmware update, and pick the file.

The first time it starts, QuranPoint asks for your language, layout and city.

After that, Settings > System > Check for Updates installs new versions over Wi-Fi.

The mushaf pages, translations and adhkar book are separate files on the SD card. They are not in this repository or its releases yet.

QuranPoint is made for the X3. Other devices are untested.

## Build

```sh
git clone --recursive https://github.com/TowardsIkhlaas/quranpoint
cd quranpoint
pio run -e default
```

## Credits

- [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader) and the [FreeInk SDK](https://github.com/Free-Ink/freeink-sdk)
- Surah names and page ornament traced from the King Fahd Complex mushaf, by way of [quran-svg](https://github.com/batoulapps/quran-svg)
- City data from [GeoNames](https://www.geonames.org), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)

## License

The original code is under the [MIT license](LICENSE). Built firmware is under GPLv3, because it includes wolfSSL. Other parts keep their own terms, listed in [licenses](licenses/README.md).
