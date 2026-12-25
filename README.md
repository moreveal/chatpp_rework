### Chat++ Rework Plugin for SAMP

**Description:**
This repository hosts a reworked version of the Chat++ plugin originally developed for San Andreas Multiplayer (SAMP). The plugin enhances the in-game chat functionality with improved text copying, color options, and better compatibility.

**Improvements:**
- **Enhanced Text Copying:** Ensures accurate copying of text regardless of the keyboard layout.
- **Colorless Copying by Default:** Text is copied without color formatting by default. Hold Shift while clicking Copy to retain colors.
- **SAMP 0.3.7 Support:** Client signatures are checked against R1, R3, R5 and DL. This check alone does not verify in-game behavior.

**Chat Positioning:**
When the chat input is open, drag the small square to its left. It brightens on hover and stays hidden when the input is closed. The chat text, scrollbar, input field, and line selection move together. You can move the chat partly beyond the screen edges; the square stays reachable. The position is saved in `Chat++.ini` beside the plugin and restored on the next launch.

**Installation:**
1. Download the latest release from the [releases page](https://github.com/moreveal/chatpp_rework/releases).
2. Close the game and place `Chat++.asi` in your ASI loader directory. Replace the previous file in place and keep your `Chat++.ini`.

**Usage:**
- Launch the game and join a server.
- Experience enhanced chat functionality immediately.

**Compatibility check (Windows):**

Chat++ chains the SA:MP window procedure when it recognizes the original entry or an existing near jump. If that optional step fails, the Windows subclass chain handles messages and the rest of the plugin still starts. While editing a line, Chat++ routes keyboard messages to the editor on the game window thread before normal dispatch.

From an x86 MSVC developer prompt, run the following with your local client files.

```bat
cl /std:c++17 /EHsc tests\Compatibility.cpp ChatEntryManager.cpp /link user32.lib
Compatibility.exe R1\samp.dll R3\samp.dll R5\samp.dll DL\samp.dll
```

The test checks both handler orders on a hidden window and maps the supplied files without executing them. In game, open chat, drag the square, hover a line, and right-click it to verify the menu.

**Contributing:**
Contributions are welcome! If you encounter any bugs or have suggestions for improvements, please submit an issue or a pull request.

**License:**
This project is licensed under the [MIT License](LICENSE).

**Credits:**
- Original Chat++ Plugin by [BlackKnigga](https://www.blast.hk/members/83040/)
- Rewritten by [moreveal](https://www.blast.hk/members/412519/)

**Links:**
- Original Chat++ Forum Thread: [Link](https://www.blast.hk/threads/20939/)
- Report Issues: [GitHub Issues](https://github.com/moreveal/chatpp_rework/issues)
- Project Repository: [GitHub Repo](https://github.com/moreveal/chatpp_rework)

**Acknowledgments:**
Special thanks to the SAMP community and contributors for their support and feedback.

**Disclaimer:**
This plugin is provided as-is without any warranties. Use at your own risk.
