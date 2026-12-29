# Archive

A Windows x64 desktop archive manager built with C++17, Qt Widgets, Rust and 7-Zip.

[Download the latest build](https://github.com/ShivendraNova/Archive/releases/latest)

Run Archive-Setup.exe for a per-user installation or unpack the entire portable ZIP and launch Archive.exe. Keep the DLLs, platforms directory and helper executables together. Builds are unsigned.

## Use

- Open or drop an archive. Search by name or folder, then Ctrl-click or Shift-click rows to extract a selection. With no selection, Extract all includes entries hidden by search.
- Choose an empty destination. Use Test to verify archive integrity. Cancellation can leave incomplete files.
- Pack files or a folder into ZIP, 7z or TAR. Single files also support GZIP, BZIP2 and XZ. Choose a new output filename outside the input folder.
- Reading depends on the bundled 7-Zip version, including supported RAR, ISO and CAB files. RAR creation and password prompts are unavailable. A compressed TAR may need two extraction steps. Use trusted files. Large listings are held in memory.

## Building

See [.github/workflows/windows.yml](.github/workflows/windows.yml) for CMake, MSVC, Qt and Cargo commands, runtime deployment and tests. The GUI calls archive-engine.exe, which launches the adjacent 7z.exe with separate arguments.

## Components

7-Zip is distributed under GNU LGPL with additional terms for some components including the unRAR restriction. See 7zip-License.txt and [7-Zip source](https://www.7-zip.org/download.html). Qt 6.8.3 is dynamically linked under LGPLv3 where applicable. See [Qt source](https://download.qt.io/archive/qt/6.8/6.8.3/single/). Users may replace these libraries with compatible modified versions and reverse engineer for debugging those modifications.
