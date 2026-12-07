# Files2FolderNext 0.1.5 — Shell menu icon compatibility

An independent native Win32/C++17 rewrite of the behavior described in the supplied Files 2 Folder 1.1.7 help and changelog. No original program code or artwork is included. The application icon is supplied by the user and embedded in the executable. This is a source preview, not a compiled or Windows-validated release.

## Build (Windows x64)

Requires a MinGW-w64 UCRT64 C++ compiler (MSYS2). No Visual Studio, .NET, Python, or third-party runtime required by the resulting app; the operating system's UCRT and Windows DLLs are used. Windows 10/11 x64 are the initial validation targets. Older Windows and ARM64 are not validated.

If the compiler is missing, open MSYS2 UCRT64 and run:

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-binutils
```

Then run `build.cmd` from Explorer or CMD. It detects `D:\msys64`, `C:\msys64`, `MSYS2_ROOT`, or a compiler on PATH. Output: `dist\Files2FolderNext.exe`. The `g++` on PATH must be a native MinGW-w64 compiler, not a POSIX Cygwin/MSYS compiler. Alternatively put the project into a GitHub repository and run the included Windows CI workflow (not run at packaging time).

## Changes in 0.1.5

- Register the context menu icon using the unquoted executable path without an icon index, improving compatibility with third-party file managers.
- After updating, run `Files2FolderNext.exe -s` to refresh the registered icon.

## Changes in 0.1.4

- Error text has no border, separate fill, or visible scrollbar. The dialog adjusts its height to the wrapped message, bounded by the monitor work area; very long errors can still be navigated with the keyboard and copied.
- Dark input fields use subdued non-client borders, with a muted focus color. Light/high-contrast modes keep native input borders.
- File movement and shell registration remain unchanged. Windows compilation and visual testing pending.

## Changes in 0.1.3

- Options and error/warning dialogs follow Windows **AppsUseLightTheme** (including changes while open). High contrast and missing theme settings fall back to system-native colors.
- Dark title bar uses DWM; dark buttons/radios keep native control semantics and are painted locally. Native edit controls use explicit background/text colors and an optional OS theme class for borders and scrollbars. Older Windows versions may retain light non-client decorations.
- Error/warning text is selectable, copyable and scrollable. The registration confirmation and success notifications remain native Windows message boxes.
- File operations, selection rules and COM registration remain unchanged. Windows build and visual testing pending.

### Manual appearance acceptance

1. Windows Settings > Personalization > Colors: choose Dark (or Custom with dark app mode). Select two files and invoke the context menu; inspect title, text, radio checked/disabled/focus states, edit fields, OK/Cancel. Try keyboard access keys and Tab, Space, Enter, Esc.
2. In the options dialog choose an invalid directory name (e.g. `bad:name`), click OK; verify error is dark and dismissing it returns to the options dialog. Copy error text. Cancel to avoid moving files.
3. Run `dist\Files2FolderNext.exe "C:\__F2F_nonexistent_test__\missing.txt"` (use a guaranteed absent path) to verify the standalone error dialog.
4. Switch app mode to Light while a dialog is open and again before opening a new dialog; repeat checks. High contrast should use normal system controls/colors. Repeat with a mixed file/folder selection to inspect disabled modes.
5. Run `tests/test.ps1` as before to verify file operations and version metadata.

## Changes in 0.1.2

- Fixed COM startup: Windows automatically appends `-Embedding` to LocalServer32. Register only the quoted executable, plus an unquoted `ServerExecutable` value. Older registrations with duplicate embedding switches are accepted by the new parser.
- Added registration checks and a duplicate-switch process smoke test to the optional `-Shell` regression suite. The normal shell invocation test checks actual file movement.
- Rebuild and run `Files2FolderNext.exe -s` to refresh the existing registration. File operation logic and artwork are unchanged. Windows compilation and real Explorer activation have not been run in the packaging environment.

## Changes in 0.1.1

- Embedded user-supplied icon in 10 sizes (16–256 px), including transparency.
- Application icon in Explorer, the classic context menu, options window and registration confirmation.
- Standard Windows VERSIONINFO (file/product version 0.1.1.0, description, product name, original filename and project name). Explorer decides which fields appear in hover infotips. No extra shell handler is installed.
- Version and icon extraction checks added to the regression script; optional shell test also checks the registered Icon value.
- File movement and selection logic unchanged from 0.1.0.

## Install / remove

Place the EXE in its permanent location before registering. Double-click it to register/unregister the context menu for the current user, no admin required. Silent commands:

```cmd
Files2FolderNext.exe -s
Files2FolderNext.exe -su
```

Run `Files2FolderNext.exe -s` once after replacing an earlier Next build to refresh the registered icon. Explorer may cache icons. The old program's registration is left unchanged. Unregister that program separately if you no longer need it. In Windows 11 use **Show more options** (classic context menu). The verb is `Files2FolderNext` with caption `Files 2 Folder Next`. This version intentionally does not use a DLL, MSIX or Explorer injection to obtain a Windows 11 first-level menu. Do not launch from an elevated Explorer; per-user COM activation is designed for normal-user Explorer.

## Behavior

- Single file: `Film™.mkv` → `Film™\Film™.mkv` immediately.
- Single directory: `目录` → `目录~\目录` immediately.
- File without an extension or a leading-dot-only name: add `~` to the folder name to avoid a conflict with the original file.
- Multiple selection: a native options dialog. Choose a shared folder name, individual folders by stem, grouping by extension (without dot; case-insensitive), or a shared folder based on current local date/time.
- Folder selections disable individual and extension grouping. All selected items must have the same parent directory. Mixed-location selections are rejected rather than moved to an unexpected location.
- Last multi-selection mode, folder name and date pattern are remembered per user. Typing in the corresponding field selects that radio button.
- Date pattern supports `yyyy yy MM M dd d HH H mm m ss s` and single-quoted literals. Default `yyyy-MM-dd_HH-mm-ss`. This is a documented subset, not full AutoHotkey date-format compatibility.
- Existing ordinary directories may be reused. A destination file/folder name collision or invalid name cancels the entire preflight. No existing files are overwritten. Runtime access/lock/IO failures can still cause partial completion; failures are reported and unmoved sources are left in place. There is no automatic undo/rollback. A selected junction/symlink is moved as an item; a reparse-point destination folder is rejected. No security guarantee against concurrent hostile directory replacement.
- File and path APIs use UTF-16 (`W` APIs) throughout and extended-length `\\?\` / `\\?\UNC\` paths. The implementation does not normalize Unicode or convert to an ANSI code page. Actual filesystem, share, shell provider, component length and permissions still limit what Windows can move. Shell selection itself can be limited by the file manager, even if the core supports longer paths.
- Same-parent rename using `MoveFileExW` without overwrite or copy flags; no copying data, scanning folder contents, persistent service or process loaded into Explorer. The process exits after the COM clients release it and a short idle period.
- Optional legacy settings: put `config.ini` next to the executable, encoded UTF-16 LE with BOM for Unicode values. The settings apply only to single selection except `ShowAtCursor`. By default names are preserved.

```ini
[Settings]
ShowAtCursor=0
Remove_Chars=0
Chars_To_Remove=!@#$%^&()
Replace_Chars=0
Chars_To_Replace=-_
```

## Validation

Use a disposable test directory for initial Explorer testing. The script creates its own temporary files and cleans only that directory. Run in Windows PowerShell:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\tests\test.ps1
```

Optional shell registration/activation smoke test (requires an interactive normal-user Explorer and no existing Next registration):

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\tests\test.ps1 -Shell
```

Then manually test the Explorer context menu on a single file and folder, 2–10 mixed items, 1000 selected files, long paths over 260 UTF-16 units (including UNC if available), locked items, pre-existing destinations, DPI scaling and Cancel. The automated CLI test checks exact Unicode names/content, all four multi-select modes, invalid names, collision preflight, 100-file batch wall time, and optionally the single-file COM activation. It has not yet been executed. For long path creation use a Windows long-path-aware tool; Explorer and Windows PowerShell 5.1 can impose their own limits. Check the EXE exits after selection processing. A successful CI build alone does not validate right-click integration or performance.

## Technical notes

`AllFilesystemObjects\shell\Files2FolderNext\DropTarget` registers a static shell verb with `MultiSelectModel=Player`. A single out-of-process COM server exposes `IDropTarget`, extracts the full selection via `CF_HDROP`/`IShellItemArray`, and defers file operations until after the COM call. This avoids passing the Explorer selection through command-line arguments, which have length limits; the optional direct command-line interface still has those OS limits.

Microsoft references:
- https://learn.microsoft.com/en-us/windows/win32/shell/samples-droptargetverb
- https://learn.microsoft.com/en-us/windows/win32/shell/how-to-employ-the-verb-selection-model
- https://learn.microsoft.com/en-us/windows/win32/shell/context-menu-handlers

Direct invocation (test/automation, not the Explorer transport):

```
Files2FolderNext.exe --quiet -- "C:\Test\file.txt"
Files2FolderNext.exe --mode each -- "C:\Test\a.txt" "C:\Test\b.txt"
Files2FolderNext.exe --mode ext -- "C:\Test\a.txt" "C:\Test\b.txt"
Files2FolderNext.exe --mode custom "New folder" -- "C:\Test\a.txt" "C:\Test\b.txt"
Files2FolderNext.exe --mode date "yyyy-MM-dd" -- "C:\Test\a.txt" "C:\Test\b.txt"
```

`--quiet` suppresses message boxes for test/automation (exit 0 success, 1 failure; cancellation is 0). The original shortcut-based unregister mechanism is replaced by double-click or `-su`. Registry preferences are retained across uninstall.
