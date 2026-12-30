# Player data in 4.0.0

Nothing is migrated. 4.0.0 reads and writes the same files in the same places and formats as 3.5.0. The code for instances, accounts, settings and pack updates was not changed.

## What is new in the data folder

| Path | Content | Can it be deleted? |
|---|---|---|
| `webview2/` | Files of the embedded browser | Yes, while the launcher is closed |
| `cache/awake-covers/` | Thumbnails, at most 200 MB | Yes |
| `<instance>/awake-cover.webp` | A cover the player chose | It is the player's choice; "Reset cover" removes it |

Original screenshots and icons are only read.

## Going back to 3.5.0

Install 3.5.0 over 4.0.0, or start the old portable version on the same data. It ignores the new files. Automatic checks of both directions are described below.

## How it was checked

`scripts/check-data-safety.py` lets the installed 3.5.0 write a disposable profile with groups, icons, overrides, a managed pack, Thai, Chinese and accented names, a read-only file, broken images, an instance behind a junction, and damaged instances. It then compares every file by hash after each step:

1. first start of 4.0.0, and a second start
2. 4.0.0 killed at five moments while starting
3. damaged thumbnails, and a thumbnail folder that cannot be written
4. the instance folder missing for one start, then back
5. 3.5.0 started again on the same data
6. a group file that cannot be read, which must not be overwritten

This runs once with instances inside the data folder and once with instances in another folder.

The installer was checked the same way under a throwaway name: 3.5.0, 4.0.0, 3.5.0 and 4.0.0 again over each other, then uninstalled. Data inside the installation folder and an unrelated file in a retired folder stayed.

Not checked: a real profile, a full disk, network folders, and versions older than 3.5.0.
