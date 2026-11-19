# Septic Suite

## Release workflow (standing instructions)

Every update ends with these steps, without asking first:

1. **Bump the version** in `CMakeLists.txt` (`project(SEPTIC_SUITE VERSION x.y.z)`): patch for fixes, minor for new features or presets.
2. **Update the walkthrough PDF.** Edit `docs/guide/make_guide.py` so it matches the change (presets, cabs, controls, defaults, installing). Then regenerate `docs/Septic-Suite-Walkthrough.pdf`:
   `SEPTIC_FONTS=<folder with Carlito-*.ttf> python3 docs/guide/make_guide.py docs/Septic-Suite-Walkthrough.pdf docs/images`
   The script needs `reportlab`, and the Carlito font from Google Fonts (google/fonts `ofl/carlito`). The version on the cover comes from `CMakeLists.txt`. Render a few pages to check the layout. The installer puts the PDF in `/Applications/Septic Suite` and on the DMG.
3. **Merge to main.** Commit on a branch, open a PR, and merge it into `main` (`gh pr merge --merge`). Then pull `main` locally.
4. **Rebuild the DMG** with `./scripts/make-installer.sh`. The script builds, runs the tests and writes `dist/Septic-Suite-<version>.dmg`. Don't publish if the tests fail.
5. **Publish it on GitHub.** Create a release with `gh release create v<version> dist/Septic-Suite-<version>.dmg --target main`, with short user-facing notes.
   Without `gh` or a Mac (for example in a cloud session that can't push tags): write the notes to `docs/release-notes/v<version>.md`, merge, then run the **Build** workflow on `main` with **release** ticked. It builds and tests the DMG on macOS and publishes the release, creating the tag itself.

The installer is unsigned unless Developer ID certificates are in the keychain (see the header of `scripts/make-installer.sh`). Note that in the release notes.

## Testing tone

You can't listen to audio. Judge tone changes with the offline tools in `Tools/` (see `Tools/README.md`): render the test DIs and compare the spectra and crest factor against a reference.
