# Release checklist for 4.0.0

Nothing here has been done yet. The branch `feature/awake-launcher-4.0` is local: not pushed, not merged, not tagged.

## Before publishing

- [ ] Read [TEST_RESULTS.md](TEST_RESULTS.md), above all the list of what was not tested.
- [x] Copy a real 3.5.0 data folder and verify 4.0.0 passively on the copy (`copy-probe.exe` + real GUI with dead proxy and synthetic offline accounts; production hashes verified unchanged).
- [ ] On an isolated copy (non-Sagi): sign in with Microsoft, start a game, install a pack from CurseForge and one from Modrinth, change a skin.
- [ ] Start it on a display with 150 % or 200 % scaling, and move the window between two displays with different scaling.
- [ ] Start it on a clean Windows 10 or 11 account without developer tools.
- [ ] Push the branch under the name `release/4.0.0`. Only branches with such a name start the `awake-build.yml` workflow, which builds both packages without publishing them. It also runs `scripts/test-windows-setup.ps1`, which needs a clean account.
- [ ] Install the workflow's setup over 3.5.0 on a computer whose data is backed up.
- [ ] Check the release notes in [docs/releases/v4.0.0.md](../releases/v4.0.0.md).

## Publishing

- [ ] Merge to `main` and push the tag `v4.0.0`. The workflow then publishes the setup, the portable archive, their checksums and the source text by itself, so push the tag last.
- [ ] Update one computer from 3.5.0 through the launcher's own updater.

## If something is wrong after publishing

- Players can install 3.5.0 over 4.0.0. Their data stays usable, see [DATA_COMPATIBILITY.md](DATA_COMPATIBILITY.md).
- Remove the release or mark it as a pre-release so that the updater stops offering it.
- `AWAKE_FRONTEND=widgets` starts the built-in widget interface if only the page is at fault.
