// eemacs::core — the settings table, and the Emacs variables behind it.

#include <eemacs/core/settings.hpp>

#include <cmath>
#include <cstdlib>

namespace eemacs::core {

namespace {

const std::vector<SettingInfo>& table() {
    // Page order: Appearance, Editor, Window, Keyboard. Within a tab, by heading.
    static const std::vector<SettingInfo> t = {
        // ── Appearance ──────────────────────────────────────────────────────
        {.id = Setting::theme, .tab = "Appearance", .group = "THEME", .title = "Theme",
         .summary = "Colours for the whole window. Every theme is checked for readable contrast.",
         .themes = true, .aliases = {"load-theme", "eemacs-theme"}},
        {.id = Setting::accent, .tab = "Appearance", .group = "THEME", .title = "Accent",
         .summary = "The colour of the cursor, the selection and whatever is chosen: the theme's own, or one of these.",
         .options = {"Theme", "Blue", "Teal", "Green", "Yellow", "Orange", "Red", "Pink", "Purple"},
         .symbol = "eemacs-accent",
         .values = {"'theme", "'blue", "'teal", "'green", "'yellow", "'orange", "'red", "'pink", "'purple"}, .tui = false},
        {.id = Setting::contrast, .tab = "Appearance", .group = "THEME", .title = "Contrast",
         .summary = "Stronger lines between panels and brighter secondary text, on any theme.",
         .options = {"Normal", "High"},
         .symbol = "eemacs-contrast", .values = {"'normal", "'high"}, .tui = false},
        {.id = Setting::code_font, .tab = "Appearance", .group = "TEXT", .title = "Code font",
         .summary = "The typeface of your files, from the coding fonts installed on this computer.",
         .options = {"Automatic", "JetBrains Mono", "Fira Code", "Cascadia Code", "Iosevka", "Source Code Pro", "Hack",
                     "IBM Plex Mono", "Ubuntu Mono", "DejaVu Sans Mono", "Monaspace Neon", "Geist Mono", "Commit Mono",
                     "Maple Mono", "Inconsolata", "Roboto Mono", "Noto Sans Mono", "Liberation Mono"},
         .symbol = "eemacs-code-font",
         .values = {"nil", "\"JetBrains Mono\"", "\"Fira Code\"", "\"Cascadia Code\"", "\"Iosevka\"", "\"Source Code Pro\"",
                    "\"Hack\"", "\"IBM Plex Mono\"", "\"Ubuntu Mono\"", "\"DejaVu Sans Mono\"", "\"Monaspace Neon\"",
                    "\"Geist Mono\"", "\"Commit Mono\"", "\"Maple Mono\"", "\"Inconsolata\"", "\"Roboto Mono\"",
                    "\"Noto Sans Mono\"", "\"Liberation Mono\""},
         .tui = false},
        {.id = Setting::ui_font, .tab = "Appearance", .group = "TEXT", .title = "Interface font",
         .summary = "The typeface of menus, tabs and panels, from the fonts installed on this computer.",
         .options = {"Automatic", "Inter", "IBM Plex Sans", "Roboto", "Noto Sans", "Source Sans 3", "Open Sans", "Ubuntu",
                     "Cantarell", "Adwaita Sans", "Geist", "Lato", "Fira Sans", "DejaVu Sans", "Liberation Sans"},
         .symbol = "eemacs-interface-font",
         .values = {"nil", "\"Inter\"", "\"IBM Plex Sans\"", "\"Roboto\"", "\"Noto Sans\"", "\"Source Sans 3\"",
                    "\"Open Sans\"", "\"Ubuntu\"", "\"Cantarell\"", "\"Adwaita Sans\"", "\"Geist\"", "\"Lato\"",
                    "\"Fira Sans\"", "\"DejaVu Sans\"", "\"Liberation Sans\""},
         .tui = false},
        {.id = Setting::ligatures, .tab = "Appearance", .group = "TEXT", .title = "Ligatures in code",
         .summary = "Draw != and -> as one joined sign, in coding fonts that have them.",
         .symbol = "eemacs-ligatures", .values = {"nil", "t"}, .tui = false},
        {.id = Setting::text_smoothing, .tab = "Appearance", .group = "TEXT", .title = "Text smoothing",
         .summary = "Greyscale suits every screen. Subpixel is sharper on an ordinary (not high-density) LCD.",
         .options = {"Greyscale", "Subpixel"},
         .symbol = "eemacs-text-smoothing", .values = {"'greyscale", "'subpixel"}, .tui = false},
        {.id = Setting::text_weight, .tab = "Appearance", .group = "TEXT", .title = "Text weight",
         .summary = "Standard strokes, or thinner ones drawn exactly as the font's outlines.",
         .options = {"Standard", "Thin"},
         .symbol = "eemacs-text-weight", .values = {"'standard", "'thin"}, .tui = false},
        {.id = Setting::ui_font_size, .tab = "Appearance", .group = "TEXT", .title = "Interface text size",
         .summary = "Menus, tabs, the status bar and popups.",
         .options = {"Small", "Medium", "Large", "Larger"},
         .symbol = "eemacs-ui-font-size", .values = {"12", "13", "14", "16"}, .tui = false, .fallback = 1},
        {.id = Setting::code_font_size, .tab = "Appearance", .group = "TEXT", .title = "Code text size",
         .summary = "The text of your files.",
         .options = {"12", "13", "14", "16", "18"},
         .symbol = "eemacs-code-font-size", .values = {"12", "13", "14", "16", "18"},
         .aliases = {"eemacs-font-size"}, .tui = false, .fallback = 2},
        {.id = Setting::line_spacing, .tab = "Appearance", .group = "TEXT", .title = "Line spacing",
         .summary = "Room between lines of code.",
         .options = {"Compact", "Normal", "Relaxed"},
         .symbol = "line-spacing", .values = {"0", "0.25", "0.5"}, .tui = false, .fallback = 1},
        {.id = Setting::cursor_style, .tab = "Appearance", .group = "TEXT", .title = "Cursor",
         .summary = "How the cursor is drawn wherever you type: files, prompts, search boxes, the terminal.",
         .options = {"Block", "Bar", "Underline"},
         .symbol = "cursor-type", .values = {"'box", "'bar", "'hbar"}},
        {.id = Setting::cursor_blink, .tab = "Appearance", .group = "TEXT", .title = "Cursor blinks",
         .summary = "Blink the cursor for a few seconds after you stop typing: on and off, or fading out and in.",
         .options = {"Off", "Blink", "Smooth"},
         .symbol = "eemacs-cursor-blink", .values = {"nil", "t", "'smooth"}, .fallback = 2},
        {.id = Setting::corners, .tab = "Appearance", .group = "SHAPE", .title = "Corners",
         .summary = "How rounded panels, cards and popups are.",
         .options = {"Square", "Soft", "Round"},
         .symbol = "eemacs-corners", .values = {"'square", "'soft", "'round"}, .tui = false, .fallback = 1},
        {.id = Setting::density, .tab = "Appearance", .group = "SHAPE", .title = "Density",
         .summary = "How much room bars, tabs and rows take: more on screen, or more air.",
         .options = {"Compact", "Comfortable", "Spacious"},
         .symbol = "eemacs-density", .values = {"'compact", "'comfortable", "'spacious"}, .tui = false, .fallback = 1},
        {.id = Setting::shadows, .tab = "Appearance", .group = "SHAPE", .title = "Shadows",
         .summary = "Popups and menus float above the window on a soft shadow.",
         .symbol = "eemacs-shadows", .values = {"nil", "t"}, .tui = false, .fallback = 1},
        {.id = Setting::animations, .tab = "Appearance", .group = "SHAPE", .title = "Animations",
         .summary = "Things glide into place. Off for no motion at all.",
         .symbol = "eemacs-animations", .values = {"nil", "t"}, .tui = false, .fallback = 1},
        {.id = Setting::window_opacity, .tab = "Appearance", .group = "SHAPE", .title = "Window opacity",
         .summary = "Let the desktop show through the window a little. Going from Solid takes effect the next time eemacs starts.",
         .options = {"Solid", "95%", "90%", "80%"},
         .symbol = "eemacs-window-opacity", .values = {"1.0", "0.95", "0.9", "0.8"}, .tui = false},

        // ── Editor ──────────────────────────────────────────────────────────
        {.id = Setting::line_numbers, .tab = "Editor", .group = "LINES", .title = "Line numbers",
         .summary = "Relative numbers count from the cursor \u2014 handy for jumping.",
         .options = {"Relative", "Absolute", "Off"},
         .symbol = "display-line-numbers-type", .values = {"'relative", "t", "nil"}},
        {.id = Setting::hl_line, .tab = "Editor", .group = "LINES", .title = "Highlight current line",
         .summary = "Shade the line the cursor is on.",
         .symbol = "global-hl-line-mode", .values = {"nil", "t"}, .aliases = {"hl-line-mode"}, .fallback = 1},
        {.id = Setting::indent_guides, .tab = "Editor", .group = "LINES", .title = "Indent guides",
         .summary = "Thin lines that show how code is nested.",
         .symbol = "eemacs-indent-guides", .values = {"nil", "t"}, .aliases = {"indent-bars-mode"},
         .tui = false, .fallback = 1},
        {.id = Setting::trailing_ws, .tab = "Editor", .group = "LINES", .title = "Show trailing spaces",
         .summary = "Mark spaces left at the end of a line.",
         .symbol = "show-trailing-whitespace", .values = {"nil", "t"}, .fallback = 1},
        {.id = Setting::change_bars, .tab = "Editor", .group = "LINES", .title = "Change marks",
         .summary = "A bar beside each line added or changed since the last commit.",
         .symbol = "eemacs-change-bars", .values = {"nil", "t"}, .tui = false, .fallback = 1},
        {.id = Setting::selection_whitespace, .tab = "Editor", .group = "LINES", .title = "Show spaces in a selection",
         .summary = "A dot for each space and an arrow for each tab in the text you select.",
         .symbol = "eemacs-selection-whitespace", .values = {"nil", "t"}, .tui = false, .fallback = 1},
        {.id = Setting::sticky_scroll, .tab = "Editor", .group = "LINES", .title = "Sticky scroll",
         .summary = "Keep the lines that open the function and blocks you are in at the top while you scroll.",
         .symbol = "eemacs-sticky-scroll", .values = {"nil", "t"}, .tui = false, .fallback = 1},
        {.id = Setting::minimap, .tab = "Editor", .group = "LINES", .title = "Minimap",
         .summary = "The whole file in miniature beside the text. Click or drag in it to go there.",
         .symbol = "eemacs-minimap", .values = {"nil", "t"}, .tui = false},
        {.id = Setting::bracket_colors, .tab = "Editor", .group = "LINES", .title = "Colour bracket pairs",
         .summary = "Give each level of nested brackets its own colour, so a bracket and the one that closes it match.",
         .symbol = "eemacs-bracket-colors", .values = {"nil", "t"}, .tui = false, .lisp = true},
        {.id = Setting::indent_size, .tab = "Editor", .group = "TYPING", .title = "Indent size",
         .summary = "Spaces per level in a new file. A file that already has indentation keeps its own.",
         .options = {"Automatic", "2", "4", "8"}, .symbol = "eemacs-indent-size", .values = {"nil", "2", "4", "8"},
         .lisp = true},
        {.id = Setting::indent_tabs, .tab = "Editor", .group = "TYPING", .title = "Indent with tabs",
         .summary = "Use a tab character for each level in a new file, not spaces.",
         .symbol = "eemacs-indent-tabs", .values = {"nil", "t"}, .lisp = true},
        {.id = Setting::auto_pairs, .tab = "Editor", .group = "TYPING", .title = "Close brackets and quotes",
         .summary = "Typing ( [ { or a quote adds the one that closes it.",
         .symbol = "eemacs-auto-pairs", .values = {"nil", "t"}, .aliases = {"electric-pair-mode"}, .fallback = 1, .lisp = true},
        {.id = Setting::vim_keys, .tab = "Editor", .group = "TYPING", .title = "Vim keys",
         .summary = "Vim's modes and motions. The first time, they are fetched from the internet.",
         .symbol = "eemacs-vim", .values = {"nil", "t"}, .lisp = true},
        {.id = Setting::match_brackets, .tab = "Editor", .group = "TYPING", .title = "Highlight matching bracket",
         .summary = "With the cursor on a bracket, mark the one it pairs with.",
         .symbol = "show-paren-mode", .values = {"nil", "t"}, .fallback = 1, .lisp = true},
        {.id = Setting::show_hidden, .tab = "Editor", .group = "TYPING", .title = "Show hidden characters",
         .summary = "Mark characters that can't be seen, or that look like another: spaces of no width, marks that turn text around.",
         .symbol = "eemacs-show-hidden", .values = {"nil", "t"}, .fallback = 1, .lisp = true},
        {.id = Setting::format_on_save, .tab = "Editor", .group = "SAVING", .title = "Format on save",
         .summary = "Lay code out with its language's formatter when saving. Auto: in Beginner mode only.",
         .options = {"Off", "Auto", "On"}, .symbol = "eemacs-format-on-save", .values = {"nil", "'beginner", "t"},
         .fallback = 1, .lisp = true},
        {.id = Setting::tidy_on_save, .tab = "Editor", .group = "SAVING", .title = "Clean up on save",
         .summary = "Remove spaces at the ends of lines, and end the file with one newline.",
         .symbol = "eemacs-tidy-on-save", .values = {"nil", "t"}, .fallback = 1, .lisp = true},
        {.id = Setting::autosave, .tab = "Editor", .group = "SAVING", .title = "Save automatically",
         .summary = "Save files without being asked, as they are (nothing is formatted).",
         .options = {"Off", "On focus change", "After a pause"}, .symbol = "eemacs-autosave",
         .values = {"nil", "'focus", "'delay"}, .lisp = true},
        {.id = Setting::preview_tabs, .tab = "Editor", .group = "FILES", .title = "Preview tabs",
         .summary = "A file clicked once opens in a tab the next one takes over; a double click keeps it.",
         .symbol = "eemacs-preview-tabs", .values = {"nil", "t"}, .fallback = 1, .lisp = true},
        {.id = Setting::native_dialogs, .tab = "Editor", .group = "FILES", .title = "System file dialogs",
         .summary = "Ask which file or folder to open with the desktop's own dialog.",
         .symbol = "eemacs-native-dialogs", .values = {"nil", "t"}, .tui = false, .fallback = 1, .lisp = true},
        {.id = Setting::restore_session, .tab = "Editor", .group = "FILES", .title = "Reopen files",
         .summary = "Open a folder with the files that were open in it last time.",
         .symbol = "eemacs-restore-session", .values = {"nil", "t"}, .fallback = 1},
        {.id = Setting::auto_reload, .tab = "Editor", .group = "FILES", .title = "Reload changed files",
         .summary = "When another program changes a file you have open, show the new contents.",
         .symbol = "eemacs-auto-reload", .values = {"nil", "t"}, .aliases = {"global-auto-revert-mode", "auto-revert-mode"}, .fallback = 1,
         .lisp = true},
        {.id = Setting::soft_wrap, .tab = "Editor", .group = "LINE LENGTH", .title = "Wrap long lines",
         .summary = "Continue them on the next row. Text and Markdown files always do.",
         .symbol = "eemacs-soft-wrap", .values = {"nil", "t"}, .tui = false},
        {.id = Setting::fill_column, .tab = "Editor", .group = "LINE LENGTH", .title = "Line length guide",
         .summary = "A faint rule where lines get too long.",
         .symbol = "global-display-fill-column-indicator-mode", .values = {"nil", "t"},
         .aliases = {"display-fill-column-indicator-mode"}, .fallback = 1},
        {.id = Setting::fill_width, .tab = "Editor", .group = "LINE LENGTH", .title = "Guide column",
         .summary = "Where the guide sits.",
         .options = {"72", "80", "100", "120"},
         .symbol = "fill-column", .values = {"72", "80", "100", "120"}, .fallback = 1},
        {.id = Setting::web_pictures, .tab = "Editor", .group = "MARKDOWN", .title = "Pictures from the web",
         .summary = "Show them in a preview. The sites they are on can tell that you opened it.",
         .symbol = "eemacs-markdown-web-pictures", .values = {"nil", "t"}, .tui = false, .lisp = true},
        {.id = Setting::sideline, .tab = "Editor", .group = "PROBLEMS", .title = "Inline problems",
         .summary = "Show errors and warnings at the end of their line.",
         .symbol = "eemacs-inline-problems", .values = {"nil", "t"}, .aliases = {"flymake-sideline-mode"},
         .fallback = 1},
        {.id = Setting::fade_unused, .tab = "Editor", .group = "PROBLEMS", .title = "Fade unused code",
         .summary = "Dim what the language server says nothing uses, and code the compiler skips.",
         .symbol = "eemacs-fade-unused", .values = {"nil", "t"}, .tui = false, .fallback = 1},
        {.id = Setting::hover_cards, .tab = "Editor", .group = "PROBLEMS", .title = "Hover cards",
         .summary = "Rest the pointer on a word or a change mark to see what it is.",
         .options = {"Off", "Quick", "Normal", "Slow"},
         .symbol = "eldoc-idle-delay", .values = {"nil", "0.2", "0.45", "1.0"}, .fallback = 2},

        // ── Window ──────────────────────────────────────────────────────────
        {.id = Setting::menu_bar, .tab = "Window", .group = "BARS", .title = "Menu bar",
         .summary = "File, Edit, View\u2026 and the command search along the top.",
         .symbol = "menu-bar-mode", .values = {"nil", "t"}, .fallback = 1},
        {.id = Setting::workspace_tabs, .tab = "Window", .group = "BARS", .title = "Workspace tabs",
         .summary = "A row of tabs that each keep their own split of panes.",
         .options = {"Automatic", "Always", "Never"},
         .symbol = "tab-bar-show", .values = {"1", "t", "nil"}, .aliases = {"tab-bar-mode"}},
        {.id = Setting::status_bar, .tab = "Window", .group = "BARS", .title = "Status bar",
         .summary = "One bar at the bottom for the whole window, or an Emacs mode line under each pane. Automatic: mode lines in Emacs Mode.",
         .options = {"Automatic", "Status bar", "Mode lines"},
         .symbol = "eemacs-status-bar", .values = {"'auto", "'frame", "'mode-line"}},
        {.id = Setting::command_search, .tab = "Window", .group = "BARS", .title = "Command search box",
         .summary = "The search box in the middle of the menu bar.",
         .symbol = "eemacs-command-search", .values = {"nil", "t"}, .tui = false, .fallback = 1},
        {.id = Setting::dock_buttons, .tab = "Window", .group = "BARS", .title = "Panel buttons",
         .summary = "The buttons at the bottom left that open the project, git, outline and terminal panels.",
         .symbol = "eemacs-panel-buttons", .values = {"nil", "t"}, .tui = false, .fallback = 1},
        {.id = Setting::status_problems, .tab = "Window", .group = "STATUS BAR", .title = "Problems",
         .summary = "How many errors and warnings the file has.",
         .symbol = "eemacs-status-problems", .values = {"nil", "t"}, .tui = false, .fallback = 1},
        {.id = Setting::status_position, .tab = "Window", .group = "STATUS BAR", .title = "Line and column",
         .summary = "Where the cursor is.",
         .symbol = "eemacs-status-position", .values = {"nil", "t"}, .tui = false, .fallback = 1},
        {.id = Setting::status_branch, .tab = "Window", .group = "STATUS BAR", .title = "Git branch",
         .summary = "The branch you are on.",
         .symbol = "eemacs-status-branch", .values = {"nil", "t"}, .tui = false, .fallback = 1},
        {.id = Setting::status_language, .tab = "Window", .group = "STATUS BAR", .title = "Language",
         .summary = "The file's language.",
         .symbol = "eemacs-status-language", .values = {"nil", "t"}, .tui = false, .fallback = 1},
        {.id = Setting::scroll_bar, .tab = "Window", .group = "PANES", .title = "Overview scroll bar",
         .summary = "A scroll bar that marks problems, changes and matches.",
         .symbol = "scroll-bar-mode", .values = {"nil", "'right"}, .fallback = 1},
        {.id = Setting::file_tabs, .tab = "Window", .group = "PANES", .title = "File tabs",
         .summary = "Open files as tabs above each pane.",
         .symbol = "global-tab-line-mode", .values = {"nil", "t"}, .aliases = {"tab-line-mode"}, .fallback = 1},
        {.id = Setting::tab_icons, .tab = "Window", .group = "PANES", .title = "Icons in tabs",
         .summary = "A file-type icon before each tab's name.",
         .symbol = "eemacs-tab-icons", .values = {"nil", "t"}, .tui = false, .fallback = 1},
        {.id = Setting::tab_close, .tab = "Window", .group = "PANES", .title = "Close buttons",
         .summary = "When a tab shows its close button.",
         .options = {"On hover", "Always", "Never"},
         .symbol = "eemacs-tab-close-buttons", .values = {"'hover", "'always", "'never"}, .tui = false},
        {.id = Setting::breadcrumbs, .tab = "Window", .group = "PANES", .title = "Breadcrumbs",
         .summary = "Folder \u203A file \u203A function above the code.",
         .symbol = "eemacs-breadcrumbs", .values = {"nil", "t"}, .aliases = {"breadcrumb-mode"}, .fallback = 1},
        {.id = Setting::project_panel, .tab = "Window", .group = "PROJECT PANEL", .title = "Project panel",
         .summary = "Your project's files beside the code.",
         .symbol = "eemacs-project-panel", .values = {"nil", "t"}, .fallback = 1},
        {.id = Setting::panel_width, .tab = "Window", .group = "PROJECT PANEL", .title = "Panel width",
         .summary = "How much room the project panel takes.",
         .options = {"Narrow", "Medium", "Wide"},
         .symbol = "eemacs-project-panel-width", .values = {"'narrow", "'medium", "'wide"}, .fallback = 1},
        {.id = Setting::panel_side, .tab = "Window", .group = "PROJECT PANEL", .title = "Panel side",
         .summary = "Which side of the window the project panel is on.",
         .options = {"Left", "Right"},
         .symbol = "eemacs-project-panel-side", .values = {"'left", "'right"}, .tui = false},
        {.id = Setting::tree_icons, .tab = "Window", .group = "PROJECT PANEL", .title = "File icons",
         .summary = "A file-type icon before each name in the project panel.",
         .symbol = "eemacs-project-icons", .values = {"nil", "t"}, .tui = false, .fallback = 1},
        {.id = Setting::tree_indent, .tab = "Window", .group = "PROJECT PANEL", .title = "Indent",
         .summary = "How far each folder's contents step in.",
         .options = {"Narrow", "Medium", "Wide"},
         .symbol = "eemacs-project-indent", .values = {"8", "12", "18"}, .tui = false, .fallback = 1},
        {.id = Setting::tree_git, .tab = "Window", .group = "PROJECT PANEL", .title = "Git status",
         .summary = "Colour changed and new files, with a letter at the right.",
         .symbol = "eemacs-project-git-status", .values = {"nil", "t"}, .tui = false, .fallback = 1},
        {.id = Setting::palette_position, .tab = "Window", .group = "POPUPS", .title = "Command palette",
         .summary = "Where the command palette and Quick Open appear.",
         .options = {"Top", "Centre"},
         .symbol = "eemacs-palette-position", .values = {"'top", "'center"}, .tui = false},
        {.id = Setting::backdrop, .tab = "Window", .group = "POPUPS", .title = "Dim behind popups",
         .summary = "Darken the window behind the command palette and dialogs.",
         .symbol = "eemacs-popup-backdrop", .values = {"nil", "t"}, .tui = false, .fallback = 1},

        // ── Keyboard ────────────────────────────────────────────────────────
        {.id = Setting::emacs_mode, .tab = "Keyboard", .group = "KEYS", .title = "Emacs Mode",
         .summary = "Lisp command names, C-x key notation, *scratch* and init.el. Every Emacs key works either way.",
         .symbol = "eemacs-profile", .values = {"'beginner", "'emacs"}},
        {.id = Setting::which_key, .tab = "Keyboard", .group = "KEYS", .title = "Key hints",
         .summary = "After a prefix like Ctrl+X, a popup lists the keys that can follow.",
         .symbol = "which-key-mode", .values = {"nil", "t"}, .fallback = 1},
        {.id = Setting::typing_boost, .tab = "Keyboard", .group = "TYPING", .title = "Instant typing",
         .summary = "Keep two processor cores awake while you type, so each key shows sooner. Uses more power while typing.",
         .options = {"Off", "On mains power", "Always"}, .symbol = "eemacs-typing-boost", .values = {"nil", "'mains", "t"},
         .tui = false, .fallback = 1},
        {.id = Setting::auto_complete, .tab = "Editor", .group = "CODE HELP", .title = "Complete as you type",
         .summary = "Offer completions by themselves after a couple of letters.",
         .symbol = "eemacs-auto-complete", .values = {"nil", "t"}, .fallback = 1, .lisp = true},
        {.id = Setting::fetch_servers, .tab = "Editor", .group = "CODE HELP", .title = "Get language servers",
         .summary = "Fetch what knows a language (its completions, its problems) the first time you open one of its files.",
         .symbol = "eemacs-auto-install-servers", .values = {"nil", "t"}, .fallback = 1, .lisp = true},
        {.id = Setting::inline_hints, .tab = "Editor", .group = "CODE HELP", .title = "Inline hints",
         .summary = "Show parameter names and types between the words of the code.",
         .symbol = "eemacs-inline-hints", .values = {"nil", "t"}, .lisp = true},
        {.id = Setting::inline_blame, .tab = "Editor", .group = "CODE HELP", .title = "Last change beside the cursor",
         .summary = "Show who last changed the current line, and when.",
         .symbol = "eemacs-inline-blame", .values = {"nil", "t"}, .fallback = 1, .lisp = true},
        {.id = Setting::term_height, .tab = "Terminal", .group = "PANEL", .title = "Height",
         .summary = "How much of the window the terminal takes.",
         .options = {"Small", "Medium", "Large"}, .symbol = "eemacs-terminal-height", .values = {"0.2", "0.3", "0.45"},
         .fallback = 1, .lisp = true},
        {.id = Setting::term_close_on_exit, .tab = "Terminal", .group = "PANEL", .title = "Close when the shell ends",
         .summary = "Typing exit closes that terminal's tab.",
         .symbol = "eemacs-terminal-close-on-exit", .values = {"nil", "t"}, .fallback = 1, .lisp = true},
        {.id = Setting::term_notify, .tab = "Terminal", .group = "PANEL", .title = "Desktop notifications",
         .summary = "When a program in a terminal wants you and you are in another app.",
         .symbol = "eemacs-terminal-notify", .values = {"nil", "t"}, .fallback = 1, .lisp = true},
        {.id = Setting::term_scrollback, .tab = "Terminal", .group = "OUTPUT", .title = "Scrollback",
         .summary = "How many lines of output to keep to scroll back through.",
         .options = {"2,000", "10,000", "100,000"}, .symbol = "eemacs-terminal-scrollback",
         .values = {"2000", "10000", "100000"}, .fallback = 1, .lisp = true},
        {.id = Setting::term_copy_on_select, .tab = "Terminal", .group = "OUTPUT", .title = "Copy on select",
         .summary = "Copy text as soon as it is selected in the terminal.",
         .symbol = "eemacs-terminal-copy-on-select", .values = {"nil", "t"}, .lisp = true},
        {.id = Setting::term_text_size, .tab = "Terminal", .group = "TEXT", .title = "Text size",
         .summary = "The terminal's text beside your code's.",
         .options = {"Smaller", "Same as code", "Larger"},
         .symbol = "eemacs-terminal-text-size", .values = {"'smaller", "'same", "'larger"}, .tui = false, .fallback = 1},
    };
    return t;
}

constexpr std::string_view kTabs[] = {"Appearance", "Editor", "Window", "Keyboard", "Terminal"};
constexpr std::string_view kTabSummaries[] = {
    "Theme, text, cursor and the shape of things.",
    "How code is drawn and what it tells you.",
    "The bars, panes and panel around your code.",
    "Shortcuts and how keys are written.",
    "The shells at the bottom of the window.",
};

[[nodiscard]] std::string_view trim(std::string_view s) noexcept {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\n')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\n')) s.remove_suffix(1);
    return s;
}

} // namespace

std::span<const SettingInfo> settings() noexcept { return table(); }

bool offered_on(const SettingInfo& s, Frontend f) noexcept { return f == Frontend::gui ? s.gui : s.tui; }

std::vector<Setting> offered_settings(Frontend f) {
    std::vector<Setting> out;
    for (const auto& s : table())
        if (offered_on(s, f)) out.push_back(s.id);
    return out;
}

std::span<const std::string_view> setting_tabs() noexcept { return kTabs; }

std::string_view setting_tab_summary(std::size_t tab) noexcept {
    return tab < std::size(kTabSummaries) ? kTabSummaries[tab] : std::string_view{};
}

const SettingInfo& info(Setting s) noexcept {
    for (const auto& i : table())
        if (i.id == s) return i;
    return table().front();
}

std::string_view setting_symbol(Setting s, Frontend f) noexcept {
    if (s == Setting::theme) return f == Frontend::gui ? "eemacs-gui-theme" : "eemacs-tui-theme";
    return info(s).symbol;
}

std::string setting_value(Setting s, int v, std::string_view theme_name) {
    if (s == Setting::theme) return "'" + std::string(theme_name);
    const auto& vals = info(s).values;
    const auto k = static_cast<std::size_t>(v);
    return std::string(k < vals.size() ? vals[k] : std::string_view("nil"));
}

std::optional<int> setting_parse(Setting s, std::string_view lisp) {
    lisp = trim(lisp);
    if (s == Setting::theme || lisp.empty()) return std::nullopt;
    const auto& i = info(s);
    for (std::size_t k = 0; k < i.values.size(); ++k)
        if (i.values[k] == lisp) return static_cast<int>(k);
    if (i.options.empty()) {
        // a switch: any non-nil value turns it on; a minor-mode argument
        // follows Emacs (positive enables, zero or negative disables)
        if (lisp == "nil") return 0;
        char* end = nullptr;
        const std::string str(lisp);
        const long n = std::strtol(str.c_str(), &end, 10);
        if (end && *end == '\0') return n > 0 ? 1 : 0;
        return 1;
    }
    // a number between the options (init.el's (setq fill-column 90)): the nearest one
    char* end = nullptr;
    const std::string str(lisp);
    const double n = std::strtod(str.c_str(), &end);
    if (end && *end == '\0' && end != str.c_str()) {
        std::optional<int> best;
        double gap = 0;
        for (std::size_t k = 0; k < i.values.size(); ++k) {
            const std::string vs(i.values[k]);
            char* ve = nullptr;
            const double v = std::strtod(vs.c_str(), &ve);
            if (!ve || *ve != '\0' || ve == vs.c_str()) continue;
            if (!best || std::abs(v - n) < gap) { best = static_cast<int>(k); gap = std::abs(v - n); }
        }
        return best;
    }
    return std::nullopt;
}

std::string lisp_unquote(std::string_view lisp) {
    lisp = trim(lisp);
    if (!lisp.empty() && lisp.front() == '\'') lisp.remove_prefix(1);
    if (lisp.size() >= 2 && lisp.front() == '"' && lisp.back() == '"') lisp = lisp.substr(1, lisp.size() - 2);
    return std::string(lisp);
}

std::string lisp_for(Setting s, int v, std::string_view theme_name) {
    if (s == Setting::theme) return "(load-theme '" + std::string(theme_name) + " t)";
    return "(setopt " + std::string(info(s).symbol) + " " + setting_value(s, v) + ")";
}

std::string setting_message(Setting s, int v, bool beginner) {
    if (s == Setting::theme || s == Setting::emacs_mode) return {};
    if (!beginner) return lisp_for(s, v);
    const SettingInfo& i = info(s);
    if (i.options.empty()) return std::string(i.title) + (v ? " on" : " off");
    const auto k = static_cast<std::size_t>(v);
    return std::string(i.title) + ": " + std::string(k < i.options.size() ? i.options[k] : std::string_view("?"));
}

} // namespace eemacs::core
