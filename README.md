![Archive desktop manager](archive.svg)

# Archive

A desktop archive manager built with C++17, Qt Widgets, Rust and 7-Zip.

[Download the latest build](https://github.com/ShivendraNova/Archive/releases/latest)

Run Archive-Setup.exe for a per-user installation or unpack the entire portable ZIP and launch Archive.exe. Keep the DLLs, platforms directory and helper executables together. Builds are unsigned.

## Use

- Create ZIP and 7z archives with optional AES-256 encryption and split volumes in MiB. Keep all parts together and open the first .001 file. The 7z format also offers solid compression and encrypted file names.
- Right-click to extract or copy paths. Ctrl+E extracts to a new folder beside the archive. Tools includes SHA-256 and shortcuts to installed 7-Zip and WinRAR managers in Program Files. External changes require reopening the archive.

- Double-click a folder to browse it. Alt+Up moves to its parent. Ctrl+F searches across the archive. Alt+E extracts selected entries or the entire archive when nothing is selected. Add files and Add folder create new archives.

- Open or drop an archive. Browse name, size, packed size, type, date, CRC and folder columns. Search by name or folder, then Ctrl-click or Shift-click rows to extract a selection. With no selection, Extract all includes entries hidden by search.
- Choose an empty destination. Extraction first runs in a temporary folder beside it. The destination receives files only after extraction succeeds; Cancel or an extraction error leaves it unchanged. Use Test integrity to check an archive.
- Encrypted archives prompt for a password when needed. Unlock archive lets you enter or replace the password before browsing. The password stays in memory for the current archive and is sent to 7-Zip through a pipe, not a command-line argument or file. It is cleared when another archive opens.
- Pack files or a folder into ZIP, 7z or TAR. Single files also support GZIP, BZIP2 and XZ. Choose a new output filename outside the input folder.
- Reading and password support depend on the bundled 7-Zip version and the archive format. The tested formats are ZIP, AES-encrypted ZIP, encrypted 7z and encrypted RAR; an existing large RAR archive was also browsed successfully. Other supported 7-Zip formats include ISO and CAB. No engine can extract every possible format. RAR creation requires a separate application. A compressed TAR may need two extraction steps. Use trusted files. Large listings are held in memory.

## Building

See [.github/workflows/windows.yml](.github/workflows/windows.yml) for CMake, MSVC, Qt and Cargo commands, runtime deployment and tests. The GUI calls archive-engine.exe, which launches the adjacent 7z.exe with separate arguments. The Rust helper stages extraction on the destination volume and moves complete results into place. It requires free space for the extracted contents and write access to the destination's parent folder.

## Components

7-Zip is distributed under GNU LGPL with additional terms for some components including the unRAR restriction. See 7zip-License.txt and [7-Zip source](https://www.7-zip.org/download.html). Qt 6.8.3 is dynamically linked under LGPLv3 where applicable. The package includes license files for Qt Base, SVG, Image Formats and PDF's Qt WebEngine source module. See [Qt source](https://download.qt.io/archive/qt/6.8/6.8.3/single/). Users may replace these libraries with compatible modified versions and reverse engineer for debugging those modifications.

## Explorer and file previews

Double-click a folder to browse it or a file to open a temporary copy with its Windows association. F3 previews the first 2 MiB as text. Use Save As before closing Archive. Extract executable files separately.

Run Explorer.ps1 beside Archive.exe to register per-user classic shell commands. Use Explorer.ps1 -Remove before moving or removing the app. On Windows 11 use Show more options. Extract Here keeps separate output if a top-level name already exists. If a move fails, check the remaining output folder shown in the status bar.

## Windows 11 direct menu

The optional ArchiveMenu COM server uses a sparse MSIX package with an external application directory. Keep the directory in place while registered. The local TEST identity is specific to the development PC. The ordinary CI build does not register this package. Build the x64 Release targets, deploy the runtime alongside Archive.exe and ArchiveMenu.dll in build/Direct, and use shell/Package-Test.ps1 only on the authorized signing machine. Register with Add-AppxPackage using the signed MSIX and the absolute external location. To unregister, use Get-AppxPackage ShivendraNova.ArchiveMenu | Remove-AppxPackage. MenuTest takes an absolute test ZIP path and invokes named-folder extraction.

Use Open with to choose an installed viewer, including for unrecognized file types. Hex preview reads the first 64 KiB. The original archive is not modified when a temporary copy is edited.

## Additional formats and themes

The local Rust reader handles unencrypted NB0 with 64-byte directory records and classic PACK with 56-byte names. It validates offsets and names. Test reads these containers without a stored checksum. Other firmware variants, OFP and OPS are unverified. ISO uses 7-Zip. Run tests/formats.py with the deployed app directory and pycdlib installed for ISO test generation. Format reference: [NB0 directory layout](https://gist.github.com/roman-yepishev/c86069d7369e0af98796f199d9f2427a).

View > Theme includes Midnight Glass, Aurora and Black Gold. Existing theme choices are retained.


## Platform builds

Windows 10 and 11 x64 use Qt 6.8, MSVC and the adjacent 7-Zip executable. Windows 10 uses the classic Explorer script. The optional direct menu requires Windows 11. The linked release may predate these source changes.

On Ubuntu 24.04 install qt6-base-dev, 7zip, CMake, a C++17 compiler and current stable Rust. Build with the commands below. Linux uses the system 7zz or 7z and desktop file associations. Explorer integration is Windows only.

```sh
cargo build --locked --release --manifest-path backend/Cargo.toml
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
cp backend/target/release/archive-engine build/
./build/Archive
```

## Firmware compatibility

The tested OnePlus 6T OPS exposes only a small embedded sparse filesystem. The app marks partial extraction and read tests explicitly. The tested OW19W12EU OFP was not readable. Neither result verifies full firmware extraction.
