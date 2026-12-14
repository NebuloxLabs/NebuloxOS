# NEBULØX OS 1.0.7 · Corresponding source and build inputs

## Native HOME

The effective HOME tree is under `src/h/RC4/Gepatchter-Quellbaum` and the accompanying build inputs under `src/h/RC4/Build-Eingaben/NEBULOX`. The directory names retain their historical layout. `scripts/Build-Phase1.ps1` is the HOME build entry point used for the frozen 1.0.7 candidate. It expects Python, PowerShell, an isolated SDK under `sdk` (devkitA64 GCC 16.1.0, libnx 4.12.0 and the candidate-B port libraries), and the upstream uLaunch 1.2.6 release ZIP under `inputs/uLaunch-1.2.6-release.zip`. Obtain that ZIP from the upstream URL and checksum in `Installation/UPSTREAM-BEZUG.tsv`.

Use the existing pinned Mesa and SDL2 recipes, effective source trees, configuration and notices carried forward from Genesis B, together with the other link inputs and source references in `Build-Nachweise`, `Quellreferenzen`, `inputs` and `Lizenzen`. The 1.0.7 HOME uses the same HOME link archives, NPDM and RomFS as candidate B. The HOME build runner also extracts an upstream uSystem into a reference-only output directory. The uSystem distributed with 1.0.7 comes from the separate build below.

## Recovery uSystem

Use a separate writable build tree and the same devkitA64 GCC 16.1.0 generation. The original verified build runner is `Recovery/build-pinned.sh`. Its build-root mapping is `/r`, with the SDK under `/r/sdk` and the source work area under `/r/build/phase-1-4`. Mount or map your local build root accordingly. The archived pinned source ZIPs and the staging paths are listed in `Recovery/UPSTREAM-SOURCES.tsv`. Each ZIP has its contents at archive root. Extract the uLaunch control tree first, then extract the five dependency archives and libnx into their declared locations.

Copy `Recovery/sources/applied-recovery/*` into `control/projects/uSystem/source/`, including the prepared main.cpp, and copy `Recovery/sources/arc-generated/ul_Results.gen.hpp` to `control/libs/uCommon/include/ul/`. The standalone `USYSTEM-RECOVERY.patch` records the change to upstream main.cpp. The applied source is already included. The input manifest identifies the effective source files and the isolated libnx static archive. Run the archived script with `libnx`, then with `usystem`. The latter produces `control/projects/uSystem/out/nx_release/uSystem.nsp` or the matching output directory reported by its upstream Makefile. Install the verified recovery artifact as `atmosphere/contents/0100000000001000/exefs.nsp` per the bilingual installation guide. This release's hashes identify the frozen build outputs.

## License material

The source archives contain the upstream license files and source-level notices. See `LIZENZHINWEISE.md` and `Lizenzen/` for the HOME and media notices. No separate signing material is required to build either component.
