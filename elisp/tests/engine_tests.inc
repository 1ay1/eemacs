// eemacs-elisp-tests, part 2 — the engine (M1 in VISION.md): keys in,
// snapshots out, buffers mirrored by change events. Included into
// elisp_test.cpp's anonymous namespace (it shares CHECK and write_init).

std::string slurp(const std::filesystem::path& p) {
    std::ifstream in(p);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

/// The selected window's buffer in a snapshot.
const eemacs::elisp::BufferView* shown(const eemacs::elisp::Snapshot& s) {
    const auto* w = s.selected_window();
    return w ? s.buffer(w->buffer) : nullptr;
}

/// A printed Lisp string's contents back (eval_to_string prints with escapes).
std::string unprint(const std::string& s) {
    if (s.size() < 2 || s.front() != '"') return s;
    std::string out;
    for (std::size_t i = 1; i + 1 < s.size(); ++i) {
        if (s[i] == '\\' && i + 2 < s.size()) {
            ++i;
            out += s[i] == 'n' ? '\n' : s[i];
        } else {
            out += s[i];
        }
    }
    return out;
}

[[nodiscard]] std::int64_t code_points(const std::string& s) {
    std::int64_t n = 0;
    for (const char c : s) n += (static_cast<unsigned char>(c) & 0xC0) != 0x80;
    return n;
}

void test_line_index() {
    std::printf("line index: positions and lines agree with a plain scan after random edits\n");
    using eemacs::elisp::Mirror;
    std::mt19937 rng(7);
    std::string cur;
    for (int i = 0; i < 3000; ++i) cur += "line " + std::to_string(i) + (i % 7 ? "" : " \u00e9\u4e2d") + "\n";
    Mirror mi(cur, eemacs::core::Lang::plain);
    const auto byte = [&](std::int64_t cp) {
        std::size_t i = 0;
        for (std::int64_t k = 0; k < cp && i < cur.size(); ++k) {
            ++i;
            while (i < cur.size() && (static_cast<unsigned char>(cur[i]) & 0xC0) == 0x80) ++i;
        }
        return i;
    };
    bool ok = true;
    for (int step = 0; step < 400 && ok; ++step) {
        const std::int64_t len = code_points(cur);
        const std::int64_t a = std::uniform_int_distribution<std::int64_t>(0, len)(rng);
        const std::int64_t b = std::min(len, a + std::uniform_int_distribution<std::int64_t>(0, 40)(rng));
        static const char* ins[] = {"", "x", "\n", "ab\ncd\n", "\u00e9", "\n\n\n"};
        const std::string in = ins[std::uniform_int_distribution<int>(0, 5)(rng)];
        const std::size_t ba = byte(a), bb = byte(b);
        cur = cur.substr(0, ba) + in + cur.substr(bb);
        mi.change(a + 1, b + 1, in);
        ok = mi.doc.text() == cur && mi.index.chars() == code_points(cur) && mi.index.lines() == mi.doc.line_count();
        for (int k = 0; k < 5 && ok; ++k) {   // a few positions: locate agrees with counting
            const std::int64_t p = std::uniform_int_distribution<std::int64_t>(0, code_points(cur))(rng);
            const std::size_t bp = byte(p);
            const int line = static_cast<int>(std::count(cur.begin(), cur.begin() + static_cast<std::ptrdiff_t>(bp), '\n'));
            const auto nl = bp == 0 ? std::string::npos : cur.rfind('\n', bp - 1);
            const std::size_t ls = nl == std::string::npos ? 0 : nl + 1;
            const auto at = mi.pos(p + 1);
            ok = at.line == line && at.col == code_points(cur.substr(ls, bp - ls));
        }
        if (!ok) std::printf("  step %d diverged\n", step);
    }
    CHECK(ok);
}

void test_engine() {
    using eemacs::elisp::engine;
    auto& e = engine();
    if (!e.ok()) return;
    const auto dir = std::filesystem::temp_directory_path() / "eemacs-engine-test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const auto file = dir / "hello.c";
    std::ofstream(file) << "int main() {\n  return 0;\n}\n";
    const auto clean = [&] { (void)e.eval("(with-current-buffer \"hello.c\" (set-buffer-modified-p nil))"); };

    {
        std::printf("engine: C-x C-f opens a real file through the minibuffer; typing edits it; C-x C-s saves\n");
        auto seq = e.keys("C-x C-f");
        CHECK(e.wait_for(seq));
        auto s = e.snapshot();
        CHECK(s->minibuffer && s->minibuffer->prompt.starts_with("Find file"));
        (void)e.keys("C-a C-k");   // the default directory, gone
        (void)e.type(file.string());
        seq = e.keys("RET");
        CHECK(e.wait_for(seq));
        s = e.snapshot();
        const auto* b = shown(*s);
        CHECK(!s->minibuffer && b && b->name == "hello.c" && b->file == file.string() && !b->modified);
        CHECK(b && b->doc.line_count() == 4 && b->doc.line(0) == "int main() {" && b->doc.lang() == eemacs::core::Lang::c);
        CHECK(s->selected_window() && s->selected_window()->point == (eemacs::core::TextPos{0, 0}));

        (void)e.keys("C-n C-e");
        seq = e.type(" // ok");
        CHECK(e.wait_for(seq));
        s = e.snapshot();
        b = shown(*s);
        CHECK(b && b->modified && b->doc.line(1) == "  return 0; // ok");
        CHECK(s->selected_window() && s->selected_window()->point == (eemacs::core::TextPos{1, 17}));

        seq = e.keys("C-x C-s");
        CHECK(e.wait_for(seq));
        s = e.snapshot();
        b = shown(*s);
        CHECK(b && !b->modified);
        CHECK(slurp(file) == "int main() {\n  return 0; // ok\n}\n");
        CHECK(s->echo.find("Wrote") != std::string::npos);

        seq = e.keys("C-/");   // undo is Emacs's own: in c-mode `/' is c-electric-slash,
        CHECK(e.wait_for(seq));  // so the self-inserts after it are their own undo group
        b = shown(*e.snapshot());
        CHECK(b && b->doc.line(1) == "  return 0; //" && b->modified);
        seq = e.keys("C-/ C-/");
        CHECK(e.wait_for(seq));
        b = shown(*e.snapshot());
        CHECK(b && b->doc.line(1) == "  return 0;");
    }
    {
        std::printf("engine: windows are Lisp's: C-x 3 splits, C-x o moves, C-x 1 joins\n");
        auto seq = e.keys("C-x 3");
        CHECK(e.wait_for(seq));
        auto s = e.snapshot();
        CHECK(s->layout.kind == eemacs::elisp::Layout::Kind::side_by_side && s->layout.kids.size() == 2);
        CHECK(s->windows.size() == 2 && s->windows[0].buffer == s->windows[1].buffer);
        const int first = s->selected;
        seq = e.keys("C-x o");
        CHECK(e.wait_for(seq));
        CHECK(e.snapshot()->selected != first);
        seq = e.keys("C-x 1");
        CHECK(e.wait_for(seq));
        s = e.snapshot();
        CHECK(s->windows.size() == 1 && s->layout.kind == eemacs::elisp::Layout::Kind::window);
    }
    {
        std::printf("engine: the mirror equals buffer-string after random edits, by keys and by Lisp\n");
        std::mt19937 rng(42);
        static const char* moves[] = {"C-f", "C-b", "C-n", "C-p", "C-a", "C-e", "M-f", "M-b", "M-<", "M->"};
        static const char* edits[] = {"DEL", "C-d", "C-k", "RET", "C-o", "C-t", "M-u", "M-d", "C-y", "C-/", "M-DEL"};
        static const char* lisp[] = {
            "(upcase-region 1 (min 30 (point-max)))",
            "(save-excursion (goto-char (point-min)) (insert \"\u00e9\u4e2d\\n\"))",
            "(put-text-property 1 (point-max) 'face 'bold)",
            "(delete-region (min 3 (point-max)) (min 9 (point-max)))",
            "(ignore-errors (transpose-lines 1))",
            "(save-excursion (goto-char (point-max)) (insert \"tail\"))"};
        bool same = true;
        for (int round = 0; round < 30 && same; ++round) {
            std::uint64_t seq = 0;
            for (int k = 0; k < 8; ++k) {
                const int r = std::uniform_int_distribution<int>(0, 2)(rng);
                if (r == 0) seq = e.keys(moves[std::uniform_int_distribution<int>(0, 9)(rng)]);
                else if (r == 1) seq = e.keys(edits[std::uniform_int_distribution<int>(0, 10)(rng)]);
                else seq = e.type("ab");
            }
            CHECK(e.wait_for(seq));
            if (round % 3 == 0) (void)e.eval(std::string("(with-current-buffer \"hello.c\" ") + lisp[std::uniform_int_distribution<int>(0, 5)(rng)] + ")");
            const std::string text = unprint(e.eval("(with-current-buffer \"hello.c\" (buffer-substring-no-properties 1 (point-max)))"));
            const std::string point = e.eval("(with-current-buffer \"hello.c\" (list (1- (line-number-at-pos)) (current-column)))");
            CHECK(e.wait_idle());
            const auto s = e.snapshot();
            const auto* b = shown(*s);
            const auto* w = s->selected_window();
            same = b && b->doc.text() == text && w &&
                   point == "(" + std::to_string(w->point.line) + " " + std::to_string(w->point.col) + ")";
            if (!same) std::printf("  round %d: mirror diverged\n", round);
        }
        CHECK(same);
        clean();
    }
    {
        std::printf("engine: the minibuffer completes: M-x lists commands with keys; C-x C-f lists files, dirs first\n");
        auto seq = e.keys("M-x");
        seq = e.type("fi-fi");
        CHECK(e.wait_for(seq));
        auto s = e.snapshot();
        CHECK(s->minibuffer && s->minibuffer->completing && s->minibuffer->category == "command");
        CHECK(s->minibuffer && s->minibuffer->total > 3 && s->minibuffer->selected == 0 && !s->minibuffer->rows.empty());
        if (s->minibuffer && !s->minibuffer->rows.empty()) {
            const auto& top = s->minibuffer->rows.front();
            CHECK(top.text == "find-file" && top.keys == "C-x C-f" && !top.annotation.empty() && !top.matches.empty());
        }
        seq = e.keys("C-n C-n");
        CHECK(e.wait_for(seq));
        CHECK(e.snapshot()->minibuffer && e.snapshot()->minibuffer->selected == 2);
        seq = e.keys("C-g");
        CHECK(e.wait_for(seq) && !e.snapshot()->minibuffer);

        std::filesystem::create_directories(dir / "sub");
        std::ofstream(dir / "sub" / "deep.txt") << "deep\n";
        (void)e.keys("C-x C-f C-a C-k");
        seq = e.type((dir.string() + "/"));
        CHECK(e.wait_for(seq));
        s = e.snapshot();
        CHECK(s->minibuffer && s->minibuffer->category == "file" && !s->minibuffer->rows.empty() &&
              s->minibuffer->rows.front().text == "sub/");
        seq = e.keys("RET");   // the selected directory: entered, not opened
        CHECK(e.wait_for(seq));
        s = e.snapshot();
        CHECK(s->minibuffer && s->minibuffer->input.ends_with("/sub/") && !s->minibuffer->rows.empty() &&
              s->minibuffer->rows.front().text == "deep.txt");
        seq = e.keys("RET");
        CHECK(e.wait_for(seq));
        s = e.snapshot();
        CHECK(!s->minibuffer && shown(*s) && shown(*s)->name == "deep.txt");
        seq = e.keys("C-x b");
        seq = e.type("hello");
        seq = e.keys("RET");
        CHECK(e.wait_for(seq) && shown(*e.snapshot()) && shown(*e.snapshot())->name == "hello.c");
    }
    {
        std::printf("engine: the \u2318 accelerators are Lisp bindings (s-s saves, s-z undoes)\n");
        bool ok = false;
        (void)e.eval(eemacs::core::cmd_keys_lisp(), &ok);
        CHECK(ok);
        CHECK(e.eval("(key-binding (kbd \"s-s\"))") == "save-buffer");
        CHECK(e.eval("(key-binding (kbd \"s-S-p\"))") == "execute-extended-command");
        CHECK(e.eval("(key-binding (kbd \"s-\\\\\"))") != "nil");
        (void)e.type("!");
        auto seq = e.send(eemacs::core::Key{.ch = U's', .super = true});
        CHECK(e.wait_for(seq));
        const auto* b = shown(*e.snapshot());
        CHECK(b && b->name == "hello.c" && !b->modified);
    }
    {
        std::printf("engine: Quick Open is project.el's project-find-file, completed in the minibuffer\n");
        const auto proj = dir / "proj";
        std::filesystem::create_directories(proj / "src");
        std::ofstream(proj / "src" / "widget.cpp") << "// w\n";
        std::ofstream(proj / "README.md") << "# r\n";
        (void)e.eval("(let ((default-directory \"" + proj.string() + "/\")) (call-process \"git\" nil nil nil \"init\" \"-q\"))");
        (void)e.eval("(setq default-directory \"" + proj.string() + "/\")");
        auto seq = e.keys("C-x p f");
        seq = e.type("widg");
        CHECK(e.wait_for(seq));
        auto s = e.snapshot();
        CHECK(s->minibuffer && s->minibuffer->completing && s->minibuffer->total >= 1);
        if (s->minibuffer && !s->minibuffer->rows.empty()) CHECK(s->minibuffer->rows.front().text.find("widget.cpp") != std::string::npos);
        seq = e.keys("RET");
        CHECK(e.wait_for(seq) && shown(*e.snapshot()) && shown(*e.snapshot())->name == "widget.cpp");
        // a click in the project panel visits through Lisp too
        (void)e.post("(eemacs-open-from-panel \"" + (proj / "README.md").string() + "\")");
        CHECK(e.wait_idle() && shown(*e.snapshot()) && shown(*e.snapshot())->name == "README.md");
        const auto& tabs = e.snapshot()->tabs;
        CHECK(tabs.size() >= 2 && tabs.back().name == "README.md");   // a new file's tab goes last
        seq = e.keys("C-x b");
        seq = e.type("hello.c");
        CHECK(e.wait_for(e.keys("RET")));
    }
    {
        std::printf("engine: the kill ring meets the OS clipboard (a kill goes out; another app's copy is yanked)\n");
        const auto seq0 = e.snapshot()->clipboard_seq;
        auto seq = e.keys("M-< C-k");
        CHECK(e.wait_for(seq));
        auto s = e.snapshot();
        CHECK(s->clipboard_seq > seq0 && !s->clipboard.empty());
        (void)e.post("(eemacs-clipboard-changed \"from another app\")");
        seq = e.keys("C-y");
        CHECK(e.wait_for(seq));
        const auto* b = shown(*e.snapshot());
        CHECK(b && b->doc.line(0).starts_with("from another app"));
        seq = e.keys("C-/ C-/");
        CHECK(e.wait_for(seq));
        clean();
    }
    {
        std::printf("engine: the start page is a buffer; recent files come from recentf\n");
        const auto cfg = dir / "cfg";
        std::filesystem::create_directories(cfg);
        bool ok = false;
        (void)e.eval("(eemacs-start \"" + cfg.string() + "\" nil)", &ok);
        CHECK(ok);
        const auto fresh = dir / "fresh.txt";
        std::ofstream(fresh) << "new\n";
        (void)e.eval("(find-file \"" + fresh.string() + "\")");
        (void)e.post("(eemacs-show-page \"Welcome\")");
        CHECK(e.wait_idle());
        auto s = e.snapshot();
        CHECK(shown(*s) && shown(*s)->name == "Welcome" && shown(*s)->read_only);
        CHECK(!s->recent.empty() && s->recent.front() == fresh.string());
        const auto seq = e.keys("C-x b");
        (void)e.type("hello.c");
        CHECK(e.wait_for(e.keys("RET")) && shown(*e.snapshot())->name == "hello.c");
        (void)seq;
    }
    {
        std::printf("engine: isearch and show-paren reach the window as overlays\n");
        (void)e.keys("C-x b");
        (void)e.type("ovl");
        (void)e.keys("RET");
        (void)e.type("foo (bar) foo baz foo");
        auto seq = e.keys("M-< C-s");
        seq = e.type("foo");
        CHECK(e.wait_for(seq));
        (void)e.eval("(isearch-lazy-highlight-new-loop)");
        (void)e.eval("(sit-for 0.3)");
        e.wait_idle();
        auto s = e.snapshot();
        const auto* w = s->selected_window();
        int cur = 0;
        if (w) for (const auto& o : w->overlays) cur += o.kind == eemacs::core::OverlayKind::current_match;
        CHECK(w && cur == 1);
        if (w) for (const auto& o : w->overlays)
            if (o.kind == eemacs::core::OverlayKind::current_match) CHECK(o.beg_line == 0 && o.beg_col == 0 && o.end_col == 3);
        seq = e.keys("RET");
        CHECK(e.wait_for(seq));
        (void)e.eval("(progn (show-paren-mode 1) (goto-char 5) (show-paren-function))");
        e.wait_idle();
        s = e.snapshot();
        w = s->selected_window();
        int paren = 0;
        if (w) for (const auto& o : w->overlays) paren += o.kind == eemacs::core::OverlayKind::paren;
        CHECK(paren >= 1);
        (void)e.eval("(progn (set-buffer-modified-p nil) (kill-buffer \"ovl\"))");
    }
    {
        std::printf("engine: Find in Project lists matching lines live; Enter jumps to the line\n");
        const auto proj = dir / "sproj";
        std::filesystem::create_directories(proj / "src");
        std::ofstream(proj / "src" / "one.c") << "int first;\nint needle_here = 1;\n";
        std::ofstream(proj / "two.txt") << "no\nstill no\na Needle too\n";
        (void)e.eval("(let ((default-directory \"" + proj.string() + "/\")) (call-process \"git\" nil nil nil \"init\" \"-q\"))");
        (void)e.eval("(setq default-directory \"" + proj.string() + "/\")");
        auto seq = e.keys("M-s p");
        seq = e.type("needle");
        CHECK(e.wait_for(seq));
        auto s = e.snapshot();
        CHECK(s->minibuffer && s->minibuffer->category == "search" && s->minibuffer->total == 2);
        if (s->minibuffer && !s->minibuffer->rows.empty()) {
            const auto& r = s->minibuffer->rows.front();
            CHECK(r.text.starts_with("src/one.c:2:") || r.text.starts_with("two.txt:3:"));
            CHECK(r.matches.size() == 6);
        }
        seq = e.type("_h");   // smart case, narrowing as you type
        CHECK(e.wait_for(seq) && e.snapshot()->minibuffer && e.snapshot()->minibuffer->total == 1);
        seq = e.keys("RET");
        CHECK(e.wait_for(seq));
        s = e.snapshot();
        CHECK(shown(*s) && shown(*s)->name == "one.c" && s->selected_window() && s->selected_window()->point.line == 1 &&
              s->selected_window()->point.col == 4);
    }
    {
        std::printf("engine: a file changed on disk comes back into its buffer (auto-revert)\n");
        const auto cfg = dir / "cfg2";
        std::filesystem::create_directories(cfg);
        (void)e.eval("(eemacs-start \"" + cfg.string() + "\" nil)");
        CHECK(e.eval("global-auto-revert-mode") == "t");
        const auto f = dir / "sproj" / "two.txt";
        std::ofstream(f) << "rewritten outside\n";
        (void)e.eval("(progn (find-file \"" + f.string() + "\") (auto-revert-buffers))");
        e.wait_idle();
        const auto* b = shown(*e.snapshot());
        CHECK(b && b->name == "two.txt" && b->doc.line(0) == "rewritten outside");
        const auto seq = e.keys("C-x b");
        (void)e.type("hello.c");
        CHECK(e.wait_for(e.keys("RET")));
        (void)seq;
    }
    {
        std::printf("engine: a C file starts clangd by itself; its problems and completions reach the window\n");
        if (e.eval("(and (executable-find \"clangd\") t)") != "t") {
            std::printf("  skipped: no clangd\n");
        } else {
            const auto c = dir / "lsp" / "prog.c";
            std::filesystem::create_directories(c.parent_path());
            std::ofstream(c) << "struct point { int xcoord; int ycoord; };\nint main(void) {\n  struct point p;\n"
                                "  int x = undefined_var;\n  return 0;\n}\n";
            (void)e.keys("C-x C-f C-a C-k");
            (void)e.type(c.string());
            CHECK(e.wait_for(e.keys("RET"), 20));
            bool got = false;
            for (int i = 0; i < 100 && !got; ++i) {
                (void)e.eval("(sit-for 0.2)");
                e.wait_idle();
                const auto* b = shown(*e.snapshot());
                got = b && !b->diagnostics.empty();
            }
            auto s = e.snapshot();
            const auto* b = shown(*s);
            CHECK(got && b && b->lsp);
            if (b && !b->diagnostics.empty()) {
                const auto& d = b->diagnostics.front();
                CHECK(d.severity == eemacs::core::DiagnosticView::Severity::error && d.beg.line == 3 &&
                      d.message.find("undefined_var") != std::string::npos);
            }
            // completion: after "p." M-/ opens the popup with both members
            (void)e.keys("M-< C-n C-n C-e RET");
            (void)e.type("p.");
            CHECK(e.wait_for(e.keys("M-/"), 20));
            s = e.snapshot();
            CHECK(s->popup && s->popup->total == 2);
            if (s->popup && s->popup->rows.size() == 2) CHECK(s->popup->rows[0].text == "xcoord" && s->popup->rows[1].text == "ycoord");
            CHECK(e.wait_for(e.keys("C-n RET"), 20));
            s = e.snapshot();
            b = shown(*s);
            CHECK(!s->popup && b && b->doc.line(3) == "  p.ycoord");
            // F12 on a use goes to its definition (xref through eglot)
            CHECK(e.wait_for(e.keys("C-a M-f M-f M-b <f12>"), 20));   // on 'ycoord'
            s = e.snapshot();
            CHECK(s->selected_window() && s->selected_window()->point.line == 0);
            (void)e.eval("(progn (set-buffer-modified-p nil) (kill-buffer))");
        }
    }
    {
        std::printf("engine: Beginner mode works like Zed (Ctrl+S/C/V/Z/X/A/F/P, Alt+arrows, typing over a selection)\n");
        const auto zf = dir / "zed.txt";
        std::ofstream(zf) << "alpha\nbeta\ngamma\n";
        (void)e.eval("(progn (setq eemacs-auto-complete nil) (find-file \"" + zf.string() + "\"))");
        (void)e.eval("(eemacs-set-profile 'beginner 'pc)");
        const auto text = [&] { return unprint(e.eval("(buffer-substring-no-properties 1 (point-max))")); };
        const auto ctrl = [](char32_t c, bool shift = false) { return eemacs::core::Key{.ch = c, .ctrl = true, .shift = shift}; };
        CHECK(e.wait_for(e.keys("M-<")));
        e.send(ctrl('c'));                       // nothing selected: copies the line
        CHECK(e.wait_for(e.send(ctrl('v'))));    // pasted above
        CHECK(text() == "alpha\nalpha\nbeta\ngamma\n");
        e.send(ctrl('a'));                       // select all, then type over it
        CHECK(e.wait_for(e.type("X")));
        CHECK(text() == "X");
        CHECK(e.wait_for(e.send(ctrl('z'))));    // undo
        CHECK(text() == "alpha\nalpha\nbeta\ngamma\n");
        (void)e.eval("(progn (goto-char (point-min)) (forward-line 2))");   // on beta
        CHECK(e.wait_for(e.send(eemacs::core::Key{.name = "up", .meta = true})));   // Alt+Up moves the line
        CHECK(text() == "alpha\nbeta\nalpha\ngamma\n");
        CHECK(e.wait_for(e.send(ctrl('k', true))));   // Ctrl+Shift+K deletes it
        CHECK(text() == "alpha\nalpha\ngamma\n");
        CHECK(e.wait_for(e.send(ctrl('x'))));    // cut the line
        CHECK(text() == "alpha\ngamma\n");
        e.send(eemacs::core::Key{.name = "right", .shift = true});   // Shift+arrows select
        e.send(eemacs::core::Key{.name = "right", .shift = true});
        CHECK(e.wait_for(e.type("Z")));
        CHECK(text() == "alpha\nZmma\n");
        CHECK(e.wait_for(e.type("(")));          // brackets pair
        CHECK(text() == "alpha\nZ()mma\n");
        CHECK(e.wait_for(e.send(ctrl('s'))));    // save
        CHECK(slurp(zf) == "alpha\nZ()mma\n" && !shown(*e.snapshot())->modified);
        CHECK(!std::filesystem::exists(dir / "zed.txt~"));   // no backup files
        e.send(ctrl('f'));                       // find: Enter next, Escape done
        (void)e.type("alp");
        CHECK(e.wait_for(e.send(eemacs::core::Key{.name = "escape"})));
        auto s = e.snapshot();
        CHECK(!s->minibuffer && s->selected_window() && s->selected_window()->point == (eemacs::core::TextPos{0, 3}));
        CHECK(e.wait_for(e.send(ctrl('p', true))));   // Ctrl+Shift+P: the command palette
        s = e.snapshot();
        CHECK(s->minibuffer && s->minibuffer->category == "command");
        CHECK(e.wait_for(e.send(eemacs::core::Key{.name = "escape"})));   // Escape closes it
        CHECK(!e.snapshot()->minibuffer);
        CHECK(e.wait_for(e.send(ctrl('p'))));   // Ctrl+P: go to file
        CHECK(e.snapshot()->minibuffer.has_value());
        CHECK(e.wait_for(e.send(eemacs::core::Key{.name = "escape"})));
        CHECK(e.eval("(key-binding (kbd \"M-x\"))") == "execute-extended-command");   // Alt+X still works

        // Emacs Mode: Emacs's keys come back, the settings are put back
        (void)e.eval("(eemacs-set-profile 'emacs 'pc)");
        CHECK(e.eval("(key-binding (kbd \"C-x\"))") == "Control-X-prefix");
        CHECK(e.eval("(key-binding (kbd \"C-s\"))") == "isearch-forward");
        CHECK(e.eval("(key-binding (kbd \"C-a\"))") == "move-beginning-of-line");
        CHECK(e.eval("(list make-backup-files delete-selection-mode)") == "(t nil)");
        // a Mac: Ctrl stays Emacs's text keys, Zed's are on Cmd
        (void)e.eval("(eemacs-set-profile 'beginner 'mac)");
        CHECK(e.eval("(key-binding (kbd \"C-a\"))") == "move-beginning-of-line");
        CHECK(e.eval("(key-binding (kbd \"s-s\"))") == "eemacs-save");
        (void)e.eval("(eemacs-set-profile 'emacs 'pc)");
        (void)e.eval("(kill-buffer)");
    }
    {
        std::printf("engine: multiple cursors (Ctrl+D, Ctrl+Shift+L, Ctrl+Alt+Down, Alt+click), one undo\n");
        const auto mf = dir / "mc.c";
        std::ofstream(mf) << "int foo = 1;\nfoo += foo;\nreturn foo;\n";
        (void)e.eval("(progn (find-file \"" + mf.string() + "\") (eemacs-set-profile 'beginner 'pc) (goto-char 6))");
        const auto text = [&] { return unprint(e.eval("(buffer-substring-no-properties 1 (point-max))")); };
        const auto ctrl = [](char32_t c, bool shift = false) { return eemacs::core::Key{.ch = c, .ctrl = true, .shift = shift}; };
        const auto esc = [&] { e.send(eemacs::core::Key{.name = "escape"}); return e.send(eemacs::core::Key{.name = "escape"}); };
        for (int i = 0; i < 4; ++i) e.send(ctrl('d'));   // the word, then each next 'foo'
        CHECK(e.wait_for(e.type("bar")));
        CHECK(text() == "int bar = 1;\nbar += bar;\nreturn bar;\n");
        auto s = e.snapshot();
        int cursors = 0;
        if (const auto* w = s->selected_window())
            for (const auto& o : w->overlays) cursors += o.kind == eemacs::core::OverlayKind::cursor;
        CHECK(cursors == 3);   // the other three are drawn
        CHECK(e.wait_for(e.send(ctrl('z'))));   // one undo, every cursor
        CHECK(text() == "int foo = 1;\nfoo += foo;\nreturn foo;\n");
        CHECK(e.wait_for(esc()));
        CHECK(e.eval("(length eemacs-mc--cursors)") == "0");
        (void)e.eval("(goto-char 6)");
        e.send(ctrl('l', true));   // every occurrence at once
        CHECK(e.wait_for(e.type("x")));
        CHECK(text() == "int x = 1;\nx += x;\nreturn x;\n");
        CHECK(e.wait_for(esc()));
        (void)e.eval("(goto-char (point-min))");
        e.send(eemacs::core::Key{.name = "down", .ctrl = true, .meta = true});   // a cursor on each line
        e.send(eemacs::core::Key{.name = "down", .ctrl = true, .meta = true});
        e.send(eemacs::core::Key{.name = "end"});
        CHECK(e.wait_for(e.type(" //")));
        CHECK(text() == "int x = 1; //\nx += x; //\nreturn x; //\n");
        CHECK(e.wait_for(esc()));
        // Alt+click adds a cursor where clicked (the start of line 2)
        (void)e.eval("(goto-char (point-min))");
        const auto id = e.snapshot()->selected;
        CHECK(e.wait_for(e.post("(eemacs-mc-add-at " + std::to_string(id) + " 1 0)")));
        CHECK(e.wait_for(e.type("> ")));
        CHECK(text() == "> int x = 1; //\n> x += x; //\nreturn x; //\n");
        // Ctrl+Shift+Right selects a word; Right ends the selection
        (void)e.eval("(progn (eemacs-mc-clear) (goto-char (point-min)))");
        CHECK(e.wait_for(e.send(eemacs::core::Key{.name = "right", .ctrl = true, .shift = true})));
        CHECK(e.eval("(and (region-active-p) t)") == "t");
        CHECK(e.wait_for(e.send(eemacs::core::Key{.name = "right"})));
        CHECK(e.eval("(and (region-active-p) t)") == "nil");
        (void)e.eval("(progn (eemacs-set-profile 'emacs 'pc) (set-buffer-modified-p nil) (kill-buffer))");
    }
    {
        std::printf("engine: init.el's bindings are the editor's bindings\n");
        const auto idir = write_init("eemacs-engine-init",
            "(global-set-key (kbd \"C-c u\") (lambda () (interactive) (insert \"from-init\")))\n");
        const auto r = e.run_init(idir / "init.el");
        CHECK(r.evaluated && !r.error);
        const auto seq = e.keys("M-< C-c u");
        CHECK(e.wait_for(seq));
        const auto* b = shown(*e.snapshot());
        CHECK(b && b->doc.line(0).starts_with("from-init"));
        std::filesystem::remove_all(idir);
        clean();
    }
    {
        std::printf("engine: an error in a command is reported, and the loop goes on\n");
        (void)e.keys("M-x");
        (void)e.type("no-such-command-xyz");
        auto seq = e.keys("RET C-g C-g M-<");
        CHECK(e.wait_for(seq));
        const auto s = e.snapshot();
        CHECK(s->alive && !s->minibuffer && s->selected_window() && s->selected_window()->point.line == 0);
    }
    {
        std::printf("engine: the collector runs between commands, never during one\n");
        // (TOTAL IDLE PENDING): in-command collections = TOTAL - IDLE.
        auto in_command = [&] {
            const auto s = e.eval("(let ((s (elispp--gc-stats))) (- (nth 0 s) (nth 1 s)))");
            return std::strtol(s.c_str(), nullptr, 10);
        };
        auto idle_gcs = [&] { return std::strtol(e.eval("(nth 1 (elispp--gc-stats))").c_str(), nullptr, 10); };
        // A command that allocates past the soft threshold (64 MB): ~96 MB of vectors.
        (void)e.eval("(global-set-key (kbd \"C-c g\") (lambda () (interactive)"
                     " (let (l) (dotimes (_ 12000) (setq l (make-vector 1000 nil))) (setq eemacs--gc-junk l))))");
        const long before = in_command(), idle0 = idle_gcs();
        CHECK(e.wait_for(e.keys("C-c g"), 30));
        CHECK(e.wait_idle(10));
        CHECK(in_command() == before);   // the command was never interrupted
        CHECK(idle_gcs() > idle0);        // the debt was paid at the idle point
        // A typing burst never collects mid-command either.
        for (int i = 0; i < 200; ++i) (void)e.type("z");
        CHECK(e.wait_for(e.keys("C-g"), 30));
        CHECK(in_command() == before);
        // A key that arrives during an idle collection doesn't wait for it:
        // keep a 2M-cons list live (tens of ms to mark) and allocate 96 MB of
        // garbage to cross the threshold, then type at once. A plain buffer,
        // so the key itself costs microseconds.
        (void)e.eval("(switch-to-buffer (get-buffer-create \"*gc-test*\"))");
        (void)e.eval("(global-set-key (kbd \"C-c g\") (lambda () (interactive)"
                     " (setq eemacs--gc-junk (make-list 2000000 'x))"
                     " (dotimes (_ 12000) (make-vector 1000 nil)) (message \"gc-armed\")))");
        auto aborts = [&] { return std::strtol(e.eval("(nth 3 (elispp--gc-stats))").c_str(), nullptr, 10); };
        const long ab0 = aborts(), idle1 = idle_gcs();
        const double el0 = std::strtod(e.eval("gc-elapsed").c_str(), nullptr);   // aborted attempts don't count
        (void)e.keys("C-c g");
        // The frame for C-c g is published just before the idle collection.
        const auto armed_by = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        while (e.snapshot()->echo != "gc-armed" && std::chrono::steady_clock::now() < armed_by) std::this_thread::yield();
        const auto t0 = std::chrono::steady_clock::now();
        const auto qseq = e.type("q");
        // Time to the frame showing the key (published before any collection).
        while (e.snapshot()->seq < qseq && std::chrono::steady_clock::now() - t0 < std::chrono::seconds(30)) std::this_thread::yield();
        const double key_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        CHECK(e.wait_for(qseq, 30));
        std::printf("  %.2f ms for a key typed as the collector starts (aborts %ld -> %ld)\n", key_ms, ab0, aborts());
        CHECK(aborts() > ab0);            // the collection stepped aside
        CHECK(e.wait_idle(10));
        CHECK(idle_gcs() > idle1);        // and was paid at a later idle point
        const double gc_ms = (std::strtod(e.eval("gc-elapsed").c_str(), nullptr) - el0) * 1e3;
        std::printf("  the collection it dodged took %.1f ms\n", gc_ms);
        // The key didn't wait for it: a fraction of the collection, on this
        // machine under this load (ctest runs suites in parallel).
        CHECK(key_ms < 5 && key_ms < gc_ms / 4);
        CHECK(in_command() == before);
        (void)e.eval("(progn (global-unset-key (kbd \"C-c g\")) (setq eemacs--gc-junk nil)"
                     " (kill-buffer \"*gc-test*\"))");
        clean();
    }
    {
        std::printf("engine: syntax colours are font-lock's faces (Emacs's own fontification)\n");
        const auto src = dir / "colours.c";
        std::ofstream(src) << "#include <stdio.h>\n/* a comment */\nint main(void) {\n    const char *s = \"hi\";\n    return 0;\n}\n";
        (void)e.keys("C-x C-f C-a C-k");
        (void)e.type(src.string());
        CHECK(e.wait_for(e.keys("RET M-<"), 30));
        auto runs = [&](int line) {
            std::string out;
            const auto* b = shown(*e.snapshot());
            if (!b) return out;
            const auto text = b->doc.line(line);
            for (const auto& sp : b->doc.syntax(line))
                out += std::string(text.substr(sp.beg, sp.end - sp.beg)) + ":" + std::to_string(static_cast<int>(sp.syntax)) + " ";
            return out;
        };
        using S = eemacs::core::Syntax;
        auto has = [&](int line, std::string_view word, S s) {
            return runs(line).find(std::string(word) + ":" + std::to_string(static_cast<int>(s))) != std::string::npos;
        };
        std::printf("  line 3: %s\n", runs(3).c_str());
        CHECK(has(0, "#include", S::preproc));
        CHECK(has(2, "int", S::type) && has(2, "main", S::function));
        CHECK(has(3, "const", S::keyword) && has(3, "\"hi\"", S::string));
        CHECK(has(3, "s", S::property));   // font-lock-variable-name-face: core's lexer has no such class
        // typing refontifies through jit-lock, as in Emacs
        CHECK(e.wait_for(e.keys("M-> C-p")));
        (void)e.keys("C-e RET");
        CHECK(e.wait_for(e.type("    while (1) {}")));
        const int typed = shown(*e.snapshot())->doc.line_count() - 2;   // above the final empty line
        std::printf("  typed:  %s\n", runs(typed).c_str());
        CHECK(has(typed, "while", S::keyword));
        (void)e.eval("(progn (set-buffer-modified-p nil) (kill-buffer))");
        // typing in a big font-locked file: jit-lock refontifies the line, the
        // mirror re-reads only the window's lines
        const auto bigc = dir / "big.c";
        {
            std::ofstream out(bigc);
            for (int i = 0; i < 20000; ++i) out << "static int f" << i << "(int x) { return x + " << i << "; /* c */ }\n";
        }
        (void)e.keys("C-x C-f C-a C-k");
        (void)e.type(bigc.string());
        CHECK(e.wait_for(e.keys("RET M-< C-n C-n C-n C-e"), 30));
        constexpr int n = 100;
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < n; ++i) CHECK(e.wait_for(e.type(i % 2 ? "x" : " ")));
        const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / n;
        std::printf("  %.0f us per keystroke in a font-locked 20k-line C file\n", us);
        // cc-mode's change hooks dominate: GNU Emacs 31 itself spends ~2.5 ms
        // per keystroke cycle here. Budget: under one frame at 120 Hz.
        CHECK(us < 8000);
        CHECK(has(3, "static", S::keyword));
        (void)e.eval("(progn (set-buffer-modified-p nil) (kill-buffer))");
        clean();
    }
    {
        std::printf("engine: any face draws as Lisp realizes it (propertize, magit/dired-style buffers)\n");
        (void)e.eval("(eemacs--colour-display)");
        (void)e.eval("(progn (switch-to-buffer (get-buffer-create \"*faces*\")) (erase-buffer)"
                     " (insert (propertize \"Head\" 'face '(:foreground \"#ff0000\" :weight bold)) \" \""
                     " (propertize \"link\" 'face 'link) \" \" (propertize \"err\" 'face '(error underline))"
                     " \" \" (propertize \"hl\" 'face '(:background \"#123456\")) \" plain\") (goto-char 1))");
        CHECK(e.wait_idle(10));
        const auto s = e.snapshot();
        const auto* b = shown(*s);
        CHECK(b && s->faces);
        auto style = [&](std::string_view word) -> const eemacs::core::FaceStyle* {
            if (!b || !s->faces) return nullptr;
            const auto text = b->doc.line(0);
            for (const auto& sp : b->doc.syntax(0))
                if (text.substr(sp.beg, sp.end - sp.beg) == word && sp.face && sp.face < s->faces->styles.size())
                    return &s->faces->styles[sp.face];
            return nullptr;
        };
        const auto* head = style("Head");
        CHECK(head && head->has_fg && head->fg == 0xff0000 && head->bold);
        const auto* link = style("link");
        CHECK(link && link->has_fg && link->underline);
        const auto* err = style("err");
        CHECK(err && err->has_fg && err->underline);
        const auto* hl = style("hl");
        CHECK(hl && hl->has_bg && hl->bg == 0x123456 && !hl->has_fg);
        CHECK(!style("plain"));
        (void)e.eval("(kill-buffer \"*faces*\")");
        clean();
    }
    {
        std::printf("engine: invisible text, display strings and overlay strings reach the window\n");
        (void)e.eval("(progn (switch-to-buffer (get-buffer-create \"*disp*\")) (erase-buffer)"
                     " (insert \"* Heading\\nbody one\\nbody two\\n* Next\\nint f(int x);\\nSECRET tail\\n\")"
                     " (add-to-invisibility-spec '(fold . t))"
                     " (let ((o (make-overlay 10 28))) (overlay-put o 'invisible 'fold))"          // lines 1-2 folded
                     " (let ((o (make-overlay 42 42))) (overlay-put o 'before-string (propertize \"x: \" 'face 'shadow)))"
                     " (put-text-property 50 56 'display \"******\")"
                     " (goto-char 1))");
        CHECK(e.wait_idle(10));
        const auto s = e.snapshot();
        const auto* w = s->selected_window();
        CHECK(w && w->display);
        if (w && w->display) {
            const auto& d = *w->display;
            CHECK(!d.hidden(0) && d.hidden(1) && d.hidden(2) && !d.hidden(3));
            const auto e0 = d.edits(0);
            CHECK(e0.size() == 1 && e0[0].text.starts_with("..."));      // the fold's ellipsis on the heading
            const auto e4 = d.edits(4);
            CHECK(e4.size() == 1 && e4[0].text == "x: " && e4[0].beg == 6 && e4[0].beg == e4[0].end);
            const auto e5 = d.edits(5);
            CHECK(e5.size() == 1 && e5[0].text == "******" && e5[0].beg == 0 && e5[0].end == 6);
            CHECK(d.display_col(4, 7) == 10);
        }
        (void)e.eval("(kill-buffer \"*disp*\")");
        clean();
    }
    {
        std::printf("engine: a customized mode-line-format / header-line-format is drawn as Lisp formats it\n");
        auto* sel = e.snapshot()->selected_window();
        CHECK(sel && !sel->mode_line && !sel->header_line);   // stock: the native bar draws
        (void)e.eval("(progn (setq-default mode-line-format '(\" \" (:propertize \"%b\" face bold) \" L%l\"))"
                     " (setq header-line-format \"hdr\"))");
        CHECK(e.wait_idle(10));
        auto s = e.snapshot();
        sel = s->selected_window();
        CHECK(sel && sel->mode_line && sel->mode_line->text.find(" L") != std::string::npos && !sel->mode_line->runs.empty());
        CHECK(sel && sel->header_line && sel->header_line->text == "hdr");
        // a part with a local-map: its [mode-line mouse-1] binding runs with a mouse event
        (void)e.eval("(progn (defvar eemacs--test-click nil)"
                     " (defun eemacs--test-ml-cmd (ev) (interactive \"e\")"
                     "   (setq eemacs--test-click (list (posn-area (event-start ev)) (windowp (posn-window (event-start ev))))))"
                     " (setq mode-line-format (list \" \" (propertize \"CLICK\" 'local-map"
                     "   (let ((m (make-sparse-keymap))) (define-key m [mode-line mouse-1] #'eemacs--test-ml-cmd) m) 'help-echo \"tip\"))))");
        CHECK(e.wait_idle(10));
        sel = e.snapshot()->selected_window();
        CHECK(sel && sel->mode_line && sel->mode_line->clicks.size() == 1 && sel->mode_line->clicks[0].help == "tip");
        if (sel && sel->mode_line && !sel->mode_line->clicks.empty()) {
            (void)e.post("(eemacs-format-line-click " + std::to_string(sel->id) + " 'mode-line " +
                         std::to_string(sel->mode_line->clicks[0].charpos) + " 'mouse-1)");
            CHECK(e.wait_idle(10));
            CHECK(e.eval("eemacs--test-click") == "(mode-line t)");
        }
        (void)e.eval("(kill-local-variable 'mode-line-format)");
        const double fs = std::strtod(e.eval("(car (benchmark-run 1000 (eemacs--frame-state)))").c_str(), nullptr) / 1000;
        std::printf("  %.1f us per frame-state with a custom mode line\n", fs * 1e6);
        CHECK(fs < 100e-6);
        (void)e.eval("(progn (setq mode-line-format nil) (setq header-line-format nil))");
        CHECK(e.wait_idle(10));
        sel = e.snapshot()->selected_window();
        CHECK(sel && sel->mode_line && sel->mode_line->none && !sel->header_line);   // nil format: no line
        (void)e.eval("(progn (kill-local-variable 'mode-line-format) (setq-default mode-line-format eemacs--stock-mode-line))");
        CHECK(e.wait_idle(10));
        CHECK(!e.snapshot()->selected_window()->mode_line);
        clean();
    }
    {
        std::printf("engine: a click on a link runs what its keymaps bind (button, help reference, dired file)\n");
        auto click_at = [&](std::string_view find) {
            // window id, line and column of FIND in the selected window's buffer
            const auto r = e.eval(std::string("(save-excursion (goto-char (point-min)) (search-forward \"") + std::string(find) +
                                  "\") (goto-char (match-beginning 0)) (format \"%d %d %d\" (eemacs--window-id (selected-window))"
                                  " (1- (line-number-at-pos)) (current-column)))");
            (void)e.post("(eemacs-click-follow " + r.substr(1, r.size() - 2) + ")");
            return e.wait_idle(10);
        };
        (void)e.eval("(progn (defvar eemacs--test-pressed nil) (switch-to-buffer (get-buffer-create \"*btn*\")) (erase-buffer)"
                     " (insert \"plain \") (insert-button \"PRESS\" 'action (lambda (b) (setq eemacs--test-pressed t))) (goto-char 1))");
        CHECK(click_at("plain") && e.eval("eemacs--test-pressed") == "nil");   // plain text: nothing
        CHECK(click_at("PRESS") && e.eval("eemacs--test-pressed") == "t");
        // *Help*: a cross-reference opens its target
        (void)e.eval("(progn (describe-function 'car) (select-window (get-buffer-window \"*Help*\")) (delete-other-windows))");
        CHECK(e.wait_idle(10));
        CHECK(click_at("cdr") && e.eval("(and (string-match-p \"cdr\" (buffer-string)) (eq major-mode 'help-mode))") == "t");
        // dired: a file name opens the file
        (void)e.eval("(progn (dired \"" + dir.string() + "\") (delete-other-windows))");
        CHECK(e.wait_idle(10));
        CHECK(click_at("colours.c") && e.eval("(buffer-name)") == "\"colours.c\"");
        (void)e.eval("(progn (kill-buffer \"*btn*\") (kill-buffer) (set-buffer-modified-p nil))");
        clean();
    }
    {
        std::printf("engine: child frames (make-frame with parent-frame) behave as Emacs 31's\n");
        CHECK(e.eval("(let* ((p (selected-frame))"
                     "       (f (make-frame `((parent-frame . ,p) (minibuffer . nil) (width . 20) (height . 3) (visibility . nil))))"
                     "       (r (list (eq (frame-parent f) p) (frame-ancestor-p p f) (frame-visible-p f) (frame-width f) (frame-height f)"
                     "                (length (frame-list)) (window-minibuffer-p (frame-root-window f)))))"
                     "  (make-frame-visible f) (set-frame-position f 7 3)"
                     "  (setq r (append r (list (frame-visible-p f) (frame-position f) (eq (frame-root-frame f) p))))"
                     "  (delete-frame f)"
                     "  (append r (list (frame-live-p f) (length (frame-list)))))") ==
              "(t t nil 20 3 2 nil t (7 . 3) t nil 1)");
        // a top-level terminal frame still can't be made (no second terminal)
        CHECK(e.eval("(condition-case nil (progn (make-frame) 'made) (error 'refused))") == "refused");
        // a click in a no-focus child frame runs the binding there, and the
        // selected window stays the parent's (corfu's candidate clicks)
        CHECK(e.eval("(let* ((p (selected-frame)) (before (selected-window)) (picked nil)"
                     "       (buf (get-buffer-create \" *cand*\"))"
                     "       (f (make-frame `((parent-frame . ,p) (minibuffer . nil) (no-accept-focus . t) (width . 20) (height . 2)))))"
                     "  (with-current-buffer buf (erase-buffer)"
                     "    (insert (propertize \"alpha\" 'keymap (let ((m (make-sparse-keymap))) (define-key m [mouse-1] (lambda (ev) (interactive \"e\") (setq picked (list 'alpha (posn-point (event-start ev)))))) m))"
                     "            \"\\nbeta\"))"
                     "  (set-window-buffer (frame-root-window f) buf)"
                     "  (let ((id (eemacs--window-id (frame-root-window f))))"
                     "    (eemacs-click id 0 2) (eemacs-click-follow id 0 2))"
                     "  (prog1 (list picked (eq (selected-window) before)) (delete-frame f) (kill-buffer buf)))") ==
              "((alpha 3) t)");
    }
    {
        std::printf("engine: a keystroke on a 100k-line buffer, end to end (queue, command, mirror, snapshot)\n");
        const auto big = dir / "big.txt";
        {
            std::ofstream out(big);
            for (int i = 0; i < 100000; ++i) out << "int x" << i << " = 42; // some code here\n";
        }
        (void)e.keys("C-x C-f C-a C-k");
        (void)e.type(big.string());
        auto seq = e.keys("RET M-> C-p C-p");
        CHECK(e.wait_for(seq, 30));
        const auto* b0 = shown(*e.snapshot());
        CHECK(b0 && b0->doc.line_count() == 100001);
        constexpr int n = 200;
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < n; ++i) CHECK(e.wait_for(e.type("a")));
        const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / n;
        std::printf("  %.0f us per keystroke, round trip\n", us);
        CHECK(us < 1000);   // budget: a keystroke, end to end, under 1 ms on a 100k-line file (today ~65 us)
        // the Lisp that describes the frame runs once per keystroke: budget 100 us
        const double fs = std::strtod(e.eval("(/ (car (benchmark-run 1000 (eemacs--frame-state))) 1000)").c_str(), nullptr);
        std::printf("  %.1f us per frame-state\n", fs * 1e6);
        CHECK(fs < 100e-6);
        const auto s = e.snapshot();
        const auto* b = shown(*s);
        CHECK(b && b->doc.line(99998).starts_with(std::string(n, 'a') + "int x99998"));
        (void)e.eval("(set-buffer-modified-p nil)");
    }
    {
        std::printf("engine: faces are Lisp's: load-theme and set-face-attribute reach the snapshot\n");
        (void)e.eval("(eemacs--colour-display)");
        (void)e.eval("(eemacs-load-theme 'modus-operandi)");
        CHECK(e.wait_idle(10));
        auto s = e.snapshot();
        CHECK(s->faces && s->faces->theme == "modus-operandi" && !s->faces->stock);
        const auto* d = s->faces ? s->faces->find("default") : nullptr;
        CHECK(d && d->has_bg && d->bg == 0xffffff && d->has_fg && d->fg == 0x000000);
        const auto* kw = s->faces ? s->faces->find("font-lock-keyword-face") : nullptr;
        CHECK(kw && kw->has_fg && kw->fg == 0x531ab6);
        const auto tick = s->faces ? s->faces->tick : 0;
        // a keystroke that changes no face shares the same face set
        CHECK(e.wait_for(e.keys("C-g")));
        CHECK(e.snapshot()->faces == s->faces);
        (void)e.eval("(set-face-attribute 'default nil :background \"#123456\")");
        CHECK(e.wait_idle(10));
        s = e.snapshot();
        d = s->faces ? s->faces->find("default") : nullptr;
        CHECK(d && d->bg == 0x123456 && s->faces->tick == tick + 1);
        // the face table is read once per change, not per keystroke: budget
        const double fs = std::strtod(e.eval("(car (benchmark-run 100 (eemacs--face-state)))").c_str(), nullptr) / 100;
        std::printf("  %.0f us per face-state read (only after a face changes)\n", fs * 1e6);
        CHECK(fs < 2e-3);
        (void)e.eval("(progn (mapc #'disable-theme custom-enabled-themes) (set-face-attribute 'default nil :background 'unspecified))");
        CHECK(e.wait_idle(10));
    }
    {
        std::printf("engine: kill-emacs ends the engine, not the process\n");
        (void)e.eval("(kill-emacs)");
        CHECK(!e.snapshot()->alive);
    }
    std::filesystem::remove_all(dir);
}
