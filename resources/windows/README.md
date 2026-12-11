# Windows resources

Windows only (MSVC builds); nothing here is used on Linux or macOS.

- `taxbroker.manifest`: UTF-8 code page and long paths, merged into every program.
- `taxbroker.rc.in`: the icon and the version information of `taxbroker.exe` and
  `taxbroker_server.exe` (`tbr_add_windows_resources` in the top-level `CMakeLists.txt` fills it
  from `project(... VERSION ...)`).
- `taxbroker.ico`: the icon, sizes 256, 48, 32 and 16 px, made once from `docs/assets/icon.png`
  (the same square as the Linux package icon; how `icon.png` is made: "Icon and logo" in
  `docs/developer/development/development.md`). To make it again, with ImageMagick 7:

  ```sh
  magick docs/assets/icon.png -resize 256x256 -background none -gravity center -extent 256x256 \
      -strip -define icon:auto-resize=256,48,32,16 resources/windows/taxbroker.ico
  ```
