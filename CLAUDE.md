# Septic Suite

## Release workflow (standing instructions)

Every update ends with these steps, without asking first:

1. **Merge to main.** Commit on a branch, open a PR, and merge it into `main` (`gh pr merge --merge`). Then pull `main` locally.
2. **Rebuild the DMG.** Bump the version in `CMakeLists.txt` (`project(SEPTIC_SUITE VERSION x.y.z)`): patch for fixes, minor for new features or presets. Then run `./scripts/make-installer.sh`. The script builds, runs the tests and writes `dist/Septic-Suite-<version>.dmg`. Don't publish if the tests fail.
3. **Publish it on GitHub.** Create a release with `gh release create v<version> dist/Septic-Suite-<version>.dmg --target main`, with short user-facing notes.

The installer is unsigned unless Developer ID certificates are in the keychain (see the header of `scripts/make-installer.sh`). Note that in the release notes.

## Testing tone

You can't listen to audio. Judge tone changes with the offline tools in `Tools/` (see `Tools/README.md`): render the test DIs and compare the spectra and crest factor against a reference.
