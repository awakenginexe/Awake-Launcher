# Design of the 4.0.0 interface

The artwork of the packs is the only colorful thing on screen. Everything around it is neutral graphite, with one blue for the main action and the current choice.

- **Tokens** are in `launcher/awake-web/src/styles/tokens.css`. The native window, title bar and dialogs use the same values from `launcher/awake/DesignTokens.cpp`.
- **Pages:** Library, Discover, Skins, Settings, and one page for each instance. A rail on the left leads to them; it shrinks to icons in a narrow window.
- **Library:** a band to continue the last instance played, then groups of covers as a grid or a compact list. Search, sort, groups and pins work in both.
- **Covers:** the image the player chose, else the newest screenshot, else a landscape drawn from the instance's id. They do not change by themselves.
- **States:** a skeleton is shown until the core has finished looking for instances. "No instances" is shown only after that.
- **Text** is in K2D, bundled with the launcher, in English, Thai, Simplified Chinese and Traditional Chinese.
- **Smallest window:** 960×600.
- **Accessibility:** everything works with the keyboard, focus is visible and returns after a dialog closes, icon buttons have names, and motion follows the system or the launcher's own setting.

`launcher/awake-web/tests/browser-smoke.mjs` checks these rules in a browser, including text that is cut off or untranslated in each language.
