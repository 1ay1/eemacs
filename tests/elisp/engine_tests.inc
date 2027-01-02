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
    Mirror mi(std::make_shared<const std::string>(cur), eemacs::core::Lang::plain, false);
    {   // a big one is counted, and written, in pieces
        std::string big;
        std::u32string chars;
        for (int i = 0; big.size() < 2'000'000; ++i) {
            const std::string l = "l\u00e9ne " + std::to_string(i * 7919) + (i % 5 ? "" : " \u4e2d\U0001f600") + (i % 11 ? "\n" : "");
            big += l;
            chars += U"l\u00e9ne ";
            for (const char c : std::to_string(i * 7919)) chars += static_cast<char32_t>(c);
            if (i % 5 == 0) chars += U" \u4e2d\U0001f600";
            if (i % 11) chars += U'\n';
        }
        big += std::string(300'000, 'x'), chars += std::u32string(300'000, U'x');
        CHECK(eemacs::elisp::utf8_of({std::u32string_view(chars).substr(0, 777'777), std::u32string_view(chars).substr(777'777)}) == big);
        const eemacs::elisp::LineIndex all(big);
        bool same = all.chars() == static_cast<std::int64_t>(chars.size()) && all.lines() == std::count(big.begin(), big.end(), '\n') + 1;
        std::int64_t at = 0;
        for (int line = 0; same && line < all.lines(); line += 1) {
            if (line % 97 == 0) same = all.start_of(line) == at && all.locate(at).line == line;
            at = static_cast<std::int64_t>(chars.find(U'\n', static_cast<std::size_t>(at))) + 1;
        }
        CHECK(same);
    }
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

void test_append_utf8() {
    std::printf("UTF-8 from a buffer's characters: plain blocks, and a letter of another kind at any place in one\n");
    std::u32string plain;
    for (int i = 0; i < 300; ++i) plain += static_cast<char32_t>('a' + i % 26);
    bool ok = true;
    for (std::size_t n = 0; n <= plain.size() && ok; ++n) {
        std::u32string in = plain.substr(0, n);
        std::string want(in.begin(), in.end()), got = "x";
        eemacs::elisp::append_utf8(got, in.data(), in.size());
        ok = got == "x" + want;
        if (n == 0) continue;
        in[n / 2] = U'\u4e2d';
        want.replace(n / 2, 1, "\u4e2d");
        got.clear();
        eemacs::elisp::append_utf8(got, in.data(), in.size());
        ok = ok && got == want;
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
        auto s = e.snapshot();   // the search runs beside the typing: its lines come when they come
        for (int i = 0; i < 500 && !(s->minibuffer && s->minibuffer->total == 2); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            s = e.snapshot();
        }
        CHECK(s->minibuffer && s->minibuffer->category == "search" && s->minibuffer->total == 2);
        if (s->minibuffer && !s->minibuffer->rows.empty()) {
            const auto& r = s->minibuffer->rows.front();
            CHECK(r.text.starts_with("src/one.c:2:") || r.text.starts_with("two.txt:3:"));
            CHECK(r.matches.size() == 6);
        }
        seq = e.type("_h");   // smart case, narrowing as you type
        CHECK(e.wait_for(seq));
        for (int i = 0; i < 500 && !(e.snapshot()->minibuffer && e.snapshot()->minibuffer->total == 1); ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        CHECK(e.snapshot()->minibuffer && e.snapshot()->minibuffer->total == 1);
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
        std::printf("engine: a language server that is slow to start or answer never holds up clicks, keys or a save\n");
        const auto python = unprint(e.eval("(or (executable-find \"python3\") \"\")"));
        if (python.empty()) {
            std::printf("  skipped: no python3\n");
        } else {
            const auto root = dir / "slow-lsp";
            std::filesystem::create_directories(root / ".git");
            std::ofstream(root / ".clang-format") << "BasedOnStyle: LLVM\n";   // so a save asks the server to format
            std::ofstream(root / "one.c") << "int one;\n";
            std::ofstream(root / "two.c") << "int two;\n";
            using Clock = std::chrono::steady_clock;
            const auto secs = [&](const std::string& form) {   // from the click to Lisp waiting for input again
                const auto t0 = Clock::now();
                (void)e.eval(form);
                return std::chrono::duration<double>(Clock::now() - t0).count();
            };
            // answers `initialize' after 4 s, everything else after 60
            (void)e.eval("(progn (require 'eglot) (setq eemacs--test-programs eglot-server-programs"
                         " eglot-server-programs '(((c-mode c-ts-mode) . (\"" + python + "\" \"" +
                         EEMACS_SLOW_LSP "\" \"4\" \"60\"))))"
                         " (setq eemacs--test-profile eemacs-beginner) (eemacs-set-profile 'beginner 'pc))");
            (void)e.eval("(find-file \"" + (root / "one.c").string() + "\")");
            (void)e.eval("(sit-for 0.1)");   // the server is being started
            const double starting = secs("(find-file \"" + (root / "two.c").string() + "\")");
            CHECK(starting < 1.5);
            bool up = false;
            for (int i = 0; i < 100 && !up; ++i) up = e.eval("(progn (sit-for 0.1) (and (eglot-managed-p) t))") == "t";
            CHECK(up);
            // one server for both files, though the second opened while it was starting
            CHECK(e.eval("(length (seq-filter (lambda (p) (member \"4\" (process-command p))) (process-list)))") == "1");
            (void)e.eval("(insert \" \")");
            const double saving = secs("(save-buffer)");
            CHECK(saving < 1.5);
            CHECK(e.eval("(buffer-modified-p)") == "nil");
            // Go to Definition gives way to the next click
            const auto t0 = Clock::now();
            e.post("(ignore-errors (goto-char 5) (call-interactively 'xref-find-definitions))");
            const bool answered = e.wait_for(e.post("(setq eemacs--test-clicked t)"), 15);
            const double jumping = std::chrono::duration<double>(Clock::now() - t0).count();
            CHECK(answered && jumping < 1.5);
            std::printf("  open while starting %.2f s, save %.2f s, click during a jump %.2f s\n", starting, saving, jumping);
            (void)e.eval("(progn (dolist (p (process-list)) (when (member \"4\" (process-command p)) (delete-process p)))"
                         // (by their files: another test's one.c gives this one a longer name)
                         " (dolist (f '(\"" + (root / "one.c").string() + "\" \"" + (root / "two.c").string() + "\"))"
                         "   (when-let* ((b (get-file-buffer f))) (with-current-buffer b (set-buffer-modified-p nil) (kill-buffer))))"
                         " (setq eglot-server-programs eemacs--test-programs)"
                         " (eemacs-set-profile (if eemacs--test-profile 'beginner 'emacs) 'pc))");
        }
    }
    {
        std::printf("engine: completions come without holding up a letter, narrow as you type, and Enter takes one with its places to fill in\n");
        const auto python = unprint(e.eval("(or (executable-find \"python3\") \"\")"));
        if (python.empty()) {
            std::printf("  skipped: no python3\n");
        } else {
            const auto root = dir / "complete-lsp";
            std::filesystem::create_directories(root / ".git");
            std::ofstream(root / "a.c") << "int main(void) {\n\n}\n";
            using Clock = std::chrono::steady_clock;
            // every list takes the server 0.4 s
            (void)e.eval("(progn (require 'eglot) (setq eemacs--test-programs eglot-server-programs"
                         " eglot-server-programs '(((c-mode c-ts-mode) . (\"" + python + "\" \"" +
                         EEMACS_COMPLETE_LSP "\" \"0.4\"))))"
                         " (setq eemacs--test-profile eemacs-beginner eemacs-auto-complete t) (eemacs-set-profile 'beginner 'pc))");
            (void)e.eval("(find-file \"" + (root / "a.c").string() + "\")");
            bool up = false;
            for (int i = 0; i < 100 && !up; ++i) up = e.eval("(progn (sit-for 0.1) (and (eglot-managed-p) t))") == "t";
            CHECK(up);
            const auto line = [&] { return unprint(e.eval("(buffer-substring-no-properties (line-beginning-position) (line-end-position))")); };
            const auto until = [&](auto&& pred) {
                for (int i = 0; i < 120; ++i) {
                    (void)e.eval("(sit-for 0.05)");
                    e.wait_idle();
                    if (pred(*e.snapshot())) return true;
                }
                return false;
            };
            const auto named = [](const char* n) { return eemacs::core::Key{.name = n}; };
            (void)e.eval("(progn (goto-char (point-min)) (forward-line 1))");
            // two letters: both are on screen before the server has said anything
            const auto t0 = Clock::now();
            CHECK(e.wait_for(e.type("pr")));
            const double typing = std::chrono::duration<double>(Clock::now() - t0).count();
            CHECK(typing < 0.35 && line() == "pr" && !e.snapshot()->popup);
            // its list (cut short: "there are more") opens when it answers
            CHECK(until([](const auto& s) { return s.popup && s.popup->total == 2; }));
            auto s = e.snapshot();
            if (s->popup && s->popup->rows.size() == 2) {
                CHECK(s->popup->rows[0].text == "print_all" && s->popup->rows[0].kind == "function" && s->popup->typed == "pr");
                CHECK(s->popup->rows[0].detail == "void");
            }
            // a third letter narrows what is there at once, and the full list follows behind it
            CHECK(e.wait_for(e.type("i")));
            CHECK(e.snapshot()->popup && e.snapshot()->popup->total == 2);
            CHECK(until([](const auto& s) { return s.popup && s.popup->total == 4; }));
            // a fourth: nothing to ask, the list had them all
            CHECK(e.wait_for(e.type("n")));
            s = e.snapshot();
            CHECK(s->popup && s->popup->total == 3 && s->popup->typed == "prin");
            // what the server says about the selected one, beside the list
            CHECK(until([](const auto& s) { return s.popup && s.popup->doc.starts_with("Says print_all"); }));
            CHECK(e.wait_for(e.send(named("down"))));
            CHECK(until([](const auto& s) { return s.popup && s.popup->doc.starts_with("Says print_line"); }));
            // Enter: the call with its brackets, the first argument selected to type over
            CHECK(e.wait_for(e.send(named("return"))));
            CHECK(!e.snapshot()->popup && line() == "print_line(text, count)");
            CHECK(e.eval("(and eemacs-snippet-mode (use-region-p) (buffer-substring-no-properties (region-beginning) (region-end)))") == "\"text\"");
            CHECK(e.wait_for(e.type("x")));
            CHECK(line() == "print_line(x, count)");
            CHECK(e.wait_for(e.send(named("tab"))));   // Tab: the next one
            CHECK(e.eval("(and (use-region-p) (buffer-substring-no-properties (region-beginning) (region-end)))") == "\"count\"");
            CHECK(e.wait_for(e.send(eemacs::core::Key{.name = "tab", .shift = true})));   // Shift+Tab: back
            CHECK(e.eval("(and (use-region-p) (buffer-substring-no-properties (region-beginning) (region-end)))") == "\"x\"");
            (void)e.send(named("tab"));
            CHECK(e.wait_for(e.type("7")));
            CHECK(line() == "print_line(x, 7)");
            CHECK(e.wait_for(e.send(named("tab"))));   // past the last: done, after the bracket
            CHECK(e.eval("(list eemacs-snippet-mode (eolp) (use-region-p))") == "(nil t nil)");
            // a place that appears twice is typed once
            (void)e.eval("(progn (delete-region (line-beginning-position) (line-end-position)) (insert \"pai\"))");
            CHECK(e.wait_for(e.type("r")));
            CHECK(until([](const auto& s) { return s.popup && s.popup->total == 1; }));
            CHECK(e.wait_for(e.send(named("tab"))));
            CHECK(line() == "pair(a, a)");
            CHECK(e.wait_for(e.type("q")));
            CHECK(line() == "pair(q, q)");
            CHECK(e.wait_for(e.send(named("escape"))));
            CHECK(e.eval("eemacs-snippet-mode") == "nil" && line() == "pair(q, q)");
            // a word typed in full, and nothing longer begins with it: no list that says it again, and Enter is Enter
            (void)e.eval("(progn (delete-region (line-beginning-position) (line-end-position)) (insert \"private_k\"))");
            CHECK(e.wait_for(e.type("e")));
            CHECK(until([](const auto& s) { return s.popup && s.popup->total == 1; }));
            CHECK(e.wait_for(e.type("y")));
            CHECK(until([](const auto& s) { return !s.popup; }));
            (void)e.eval("(sit-for 0.7)");
            e.wait_idle();
            CHECK(!e.snapshot()->popup);
            const std::string lines_before = e.eval("(count-lines (point-min) (point-max))");
            CHECK(e.wait_for(e.send(named("return"))));
            CHECK(!e.snapshot()->popup && e.eval("(count-lines (point-min) (point-max))") != lines_before);
            CHECK(unprint(e.eval("(save-excursion (forward-line -1) (string-trim (buffer-substring-no-properties (line-beginning-position) (line-end-position))))")) == "private_key");
            // erasing a letter lists again
            (void)e.eval("(progn (delete-region (line-beginning-position) (line-end-position)) (insert \"prinx\"))");
            CHECK(e.wait_for(e.send(named("backspace"))));
            CHECK(line() == "prin" && until([](const auto& s) { return s.popup && s.popup->total == 3; }));
            // Escape closes it, and an answer on its way doesn't open it again
            CHECK(e.wait_for(e.send(named("escape"))));
            (void)e.eval("(sit-for 0.7)");
            e.wait_idle();
            CHECK(!e.snapshot()->popup);
            (void)e.eval("(progn (dolist (p (process-list)) (when (member \"0.4\" (process-command p)) (delete-process p)))"
                         " (with-current-buffer \"a.c\" (set-buffer-modified-p nil) (kill-buffer))"
                         " (setq eglot-server-programs eemacs--test-programs))");
            // no server and nothing else to ask: the names already in the file
            const auto wf = dir / "words.zz";
            std::ofstream(wf) << "alpha_beta = 1\nalpha_gamma = 2\n\n";
            (void)e.eval("(progn (find-file \"" + wf.string() + "\") (prog-mode) (goto-char (point-max)))");
            CHECK(e.wait_for(e.type("al")));
            s = e.snapshot();
            CHECK(s->popup && s->popup->total == 2);
            if (s->popup && s->popup->rows.size() == 2) CHECK(s->popup->rows[0].text == "alpha_gamma" && s->popup->rows[1].text == "alpha_beta");
            CHECK(e.wait_for(e.send(named("return"))));
            CHECK(line() == "alpha_gamma" && !e.snapshot()->popup);
            (void)e.eval("(progn (set-buffer-modified-p nil) (kill-buffer)"
                         " (eemacs-set-profile (if eemacs--test-profile 'beginner 'emacs) 'pc))");
        }
    }
    {
        std::printf("engine: nothing moves under the typing: problems wait for a pause, stay with their text, and hints stay off the line typed\n");
        const auto python = unprint(e.eval("(or (executable-find \"python3\") \"\")"));
        if (python.empty()) {
            std::printf("  skipped: no python3\n");
        } else {
            const auto root = dir / "calm-lsp";
            std::filesystem::create_directories(root / ".git");
            std::ofstream(root / "a.c") << "\nint bad;\nf(1);\n\n";
            (void)e.eval("(progn (require 'eglot) (setq eemacs--test-programs eglot-server-programs eemacs--test-hints eemacs-inline-hints eemacs-inline-hints t"
                         " eglot-server-programs '(((c-mode c-ts-mode) . (\"" + python + "\" \"" + EEMACS_CALM_LSP "\" \"calm\"))))"
                         " (setq eemacs--test-profile eemacs-beginner) (eemacs-set-profile 'beginner 'pc))");
            (void)e.eval("(find-file \"" + (root / "a.c").string() + "\")");
            const auto until = [&](auto&& pred, int tries = 120) {
                for (int i = 0; i < tries; ++i) {
                    (void)e.eval("(sit-for 0.03)");
                    e.wait_idle();
                    const auto s = e.snapshot();
                    const auto* b = shown(*s);
                    const auto* w = s->selected_window();
                    if (b && w && pred(*b, *w)) return true;
                }
                return false;
            };
            const auto hint_on = [](const auto& w, int line) { return w.display && !w.display->plain(line); };
            CHECK(until([&](const auto& b, const auto& w) { return b.diagnostics.size() == 1 && b.diagnostics[0].beg.line == 1 && hint_on(w, 2); }));
            // a line put in above: the mark is on its word at once, not where it was reported
            (void)e.eval("(goto-char (point-min))");
            CHECK(e.wait_for(e.send(eemacs::core::Key{.name = "return"})));
            {
                const auto s = e.snapshot();
                const auto* b = shown(*s);
                CHECK(b && b->diagnostics.size() == 1 && b->diagnostics[0].beg.line == 2 && b->diagnostics[0].beg.col == 4);
            }
            // typing something wrong: nothing about it, however long the server has had to say so, until typing pauses
            (void)e.eval("(goto-char (point-max))");
            for (const char* k : {"b", "a", "d", " ", "f", "(", "2"}) {
                CHECK(e.wait_for(e.type(k)));
                (void)e.eval("(sit-for 0.08)");
                e.wait_idle();
                const auto s = e.snapshot();
                const auto* b = shown(*s);
                const auto* w = s->selected_window();
                CHECK(b && b->diagnostics.size() == 1 && b->diagnostics[0].beg.line == 2);
                CHECK(w && !hint_on(*w, 5) && hint_on(*w, 3));
            }
            CHECK(until([](const auto& b, const auto&) { return b.diagnostics.size() == 2; }));
            // the line typed has no hint while the cursor is on it; it has once the cursor leaves
            CHECK(!until([&](const auto&, const auto& w) { return hint_on(w, 5); }, 15));
            CHECK(e.wait_for(e.send(eemacs::core::Key{.name = "up"})));
            CHECK(until([&](const auto&, const auto& w) { return hint_on(w, 5); }));
            // a key on a line with a problem: its label goes with that key
            (void)e.eval("(progn (goto-char (point-min)) (forward-line 2) (end-of-line))");
            CHECK(e.wait_for(e.type("x")));
            {
                const auto s = e.snapshot();
                const auto* b = shown(*s);
                CHECK(b && b->diagnostics.size() == 1 && b->diagnostics[0].beg.line == 5);
            }
            (void)e.eval("(progn (dolist (p (process-list)) (when (member \"calm\" (process-command p)) (delete-process p)))"
                         " (with-current-buffer \"a.c\" (set-buffer-modified-p nil) (kill-buffer))"
                         " (setq eglot-server-programs eemacs--test-programs eemacs-inline-hints eemacs--test-hints)"
                         " (eemacs-set-profile (if eemacs--test-profile 'beginner 'emacs) 'pc))");
        }
    }
    {
        std::printf("engine: Emacs's own apps have a bar of buttons, Tab its own job in them, and work with nothing set up\n");
        (void)e.eval("(setq eemacs--test-profile eemacs-beginner eemacs--test-panels eemacs-has-panels)");
        (void)e.eval("(progn (eemacs-set-profile 'beginner 'pc) (setq eemacs-has-panels t))");
        // the calculator: its bar is on screen, a click on it does it
        (void)e.eval("(progn (find-file \"" + (dir / "bar.txt").string() + "\") (require 'calc-ext) (calc) (calc-push 12) (calc-push 30))");
        e.wait_idle();
        const auto bar_of = [&](std::string_view label) {
            const auto s = e.snapshot();
            const auto* w = s->selected_window();
            if (w) for (std::size_t i = 0; i < w->app_bar.size(); ++i) if (w->app_bar[i].label == label) return static_cast<int>(i);
            return -1;
        };
        const auto press = [&](std::string_view label) {
            (void)e.eval("(eemacs-app-act (eemacs--window-id (selected-window)) " + std::to_string(bar_of(label)) + ")");
        };
        CHECK(bar_of("Clear") >= 0 && bar_of("Send") < 0);
        press("Drop");
        CHECK(e.eval("(calc-stack-size)") == "1");
        press("Clear");
        CHECK(e.eval("(calc-stack-size)") == "0");
        press("Close");
        // text to edit has none
        (void)e.eval("(switch-to-buffer \"bar.txt\")");
        e.wait_idle();
        CHECK(e.snapshot()->selected_window() && e.snapshot()->selected_window()->app_bar.empty());
        // a mail can be sent: C-c is Copy, so its keys can't
        (void)e.eval("(progn (setq eemacs--test-sent nil) (require 'message) (message-mail \"ann@test\" \"Hi\")"
                     " (setq-local message-send-mail-function (lambda () (setq eemacs--test-sent (message-field-value \"To\"))) message-interactive nil))");
        e.wait_idle();
        CHECK(bar_of("Send") == 0 && e.snapshot()->selected_window()->app_bar[0].primary);
        press("Send");
        CHECK(e.eval("eemacs--test-sent") == "\"ann@test\"");
        (void)e.eval("(dolist (b (buffer-list)) (when (string-match-p \"mail\" (buffer-name b)) (with-current-buffer b (set-buffer-modified-p nil)) (let (kill-buffer-query-functions) (kill-buffer b))))");
        // Tab: folds a heading in Org, indents in code
        CHECK(e.eval("(with-temp-buffer (switch-to-buffer (current-buffer)) (org-mode) (insert \"* A\\ntext\\n\") (goto-char 1) (eemacs-tab) (prog1 (list (buffer-string) (and (invisible-p 6) t)) (switch-to-buffer \"bar.txt\")))")
                  .find("\" t)") != std::string::npos);
        CHECK(e.eval("(with-temp-buffer (emacs-lisp-mode) (eemacs-tab) (string-blank-p (buffer-string)))") == "0");
        // where the sun rises, from the time zone; what the directory says of a mail provider
        CHECK(e.eval("(if (file-readable-p \"/usr/share/zoneinfo/zone1970.tab\") (let ((p (eemacs--zone-place \"America/New_York\"))) (list (round (car p)) (round (nth 1 p)) (nth 2 p))) '(41 -74 \"New York\"))") ==
              "(41 -74 \"New York\")");
        CHECK(e.eval("(eemacs-mail--read-directory (car (with-temp-buffer (insert \"<clientConfig><emailProvider id='x'>"
                     "<incomingServer type='imap'><hostname>a.x</hostname><port>143</port><socketType>STARTTLS</socketType></incomingServer>"
                     "<incomingServer type='imap'><hostname>i.x</hostname><port>993</port><socketType>SSL</socketType></incomingServer>"
                     "<incomingServer type='pop3'><hostname>p.x</hostname><port>995</port><socketType>SSL</socketType></incomingServer>"
                     "<outgoingServer type='smtp'><hostname>s.x</hostname><port>587</port><socketType>STARTTLS</socketType></outgoingServer>"
                     "</emailProvider></clientConfig>\") (require 'xml) (xml-parse-region (point-min) (point-max)))))") == "((\"i.x\" 993 ssl) (\"s.x\" 587 starttls))");
        // mail for the first time: it asks what to set up, and an address is enough (saved nowhere here, nothing connected to)
        CHECK(e.eval("(let (said saved started) (require 'gnus) (require 'gnus-start) (require 'smtpmail) (require 'message)"
                     " (cl-letf* (((symbol-function 'eemacs--choose) (lambda (_p &rest c) (car c)))"
                     "            ((symbol-function 'read-string) (lambda (p &rest _) (push p said) (if (string-match-p \"name\" p) \"Ann\" \"ann@posteo.de\")))"
                     "            ((symbol-function 'customize-save-variable) (lambda (v x &rest _) (push (cons v x) saved) (set v x)))"
                     "            ((symbol-function 'gnus-1) (lambda (&rest _) (setq started t))) (process-environment (cons \"NNTPSERVER\" process-environment))"
                     "            (gnus-init-file \"/nonexistent/.gnus\") (gnus-select-method '(nntp \"news\")) (gnus-secondary-select-methods nil)"
                     "            (user-full-name \"\") (user-mail-address \"\") (send-mail-function 'sendmail-query-once) (message-send-mail-function 'message--default-send-mail-function)"
                     "            (smtpmail-smtp-server nil) (smtpmail-smtp-service 25) (smtpmail-stream-type nil) (smtpmail-smtp-user nil))"
                     "   (let ((asked (eemacs-mail--needs-setup-p))) (call-interactively 'eemacs-mail)"
                     "     (list asked (length said) smtpmail-smtp-server smtpmail-smtp-service (nth 1 (assq 'nnimap-address (car gnus-secondary-select-methods))) (eemacs-mail--needs-setup-p) started))))") ==
              "(t 2 \"posteo.de\" 465 \"posteo.de\" nil t)");
        // what is set up is still there next time: written to the settings file
        CHECK(e.eval("(let ((custom-file \"" + (dir / "mail-custom.el").string() + "\") (user-init-file nil)) (require 'smtpmail) (eemacs-mail--save 'smtpmail-smtp-server \"s.test\")"
                     " (prog1 (with-temp-buffer (insert-file-contents custom-file) (and (search-forward \"s.test\" nil t) t))"
                     "   (let ((user-init-file custom-file)) (custom-reevaluate-setting 'smtpmail-smtp-server) (put 'smtpmail-smtp-server 'saved-value nil) (setq smtpmail-smtp-server nil))))") == "t");
        // two files compared: what differs is coloured, and it ends with the windows as they were
        std::ofstream(dir / "cmp1.txt") << "one\ntwo\nthree\n";
        std::ofstream(dir / "cmp2.txt") << "one\n2\nthree\n";
        (void)e.eval("(progn (eemacs--colour-display) (eemacs-load-theme 'modus-vivendi) (delete-other-windows) (find-file \"" + (dir / "cmp1.txt").string() + "\") (eemacs-compare-files \"" + (dir / "cmp2.txt").string() + "\") (sit-for 0.1))");
        e.wait_idle();
        {
            const auto s = e.snapshot();
            int washed = 0;
            for (const auto& w : s->windows)
                for (const auto& o : w.overlays)
                    if (o.kind == eemacs::core::OverlayKind::face && s->faces && o.face < s->faces->styles.size() && s->faces->styles[o.face].has_bg && o.beg_line == 1) ++washed;
            CHECK(s->windows.size() >= 3 && washed >= 2 && bar_of("Done") >= 0);
            if (washed < 2) std::printf("  got %s\n", e.eval("(list (buffer-name) (eemacs--face-style 'ediff-current-diff-A) (mapcar #'eemacs--window-overlays (window-list)))").c_str());
        }
        press("Done");
        CHECK(e.eval("(list (length (window-list)) (buffer-name))") == "(1 \"cmp1.txt\")");
        // a definition with no language server and no TAGS file: the project is searched
        if (!unprint(e.eval("(or (executable-find \"rg\") \"\")")).empty()) {
            const auto root = dir / "defs";
            std::filesystem::create_directories(root / ".git");
            std::ofstream(root / "a.py") << "class Pen:\n    def draw(self):\n        return ink(1)\n\ndef ink(n):\n    return n\n";
            std::ofstream(root / "b.c") << "static int spill(int n) {\n    int ink2 = 1;\n    return spill(n);\n}\n";
            (void)e.eval("(progn (require 'xref) (find-file \"" + (root / "a.py").string() + "\"))");
            const auto at = [&](const std::string& name) {
                return e.eval("(mapcar (lambda (x) (let ((l (xref-item-location x))) (list (file-name-nondirectory (xref-file-location-file l)) (xref-file-location-line l)))) (xref-backend-definitions 'eemacs-text \"" + name + "\"))");
            };
            CHECK(e.eval("(xref-find-backend)") == "eemacs-text");
            CHECK(at("ink") == "((\"a.py\" 5))" && at("Pen") == "((\"a.py\" 1))" && at("draw") == "((\"a.py\" 2))" && at("spill") == "((\"b.c\" 1))");
            CHECK(e.eval("(sort (mapcar #'car (eemacs-text-symbols \"\")) #'string<)") == "(\"Pen\" \"draw\" \"ink\" \"spill\")");
        }
        (void)e.eval("(progn (dolist (b (buffer-list)) (when (buffer-file-name b) (with-current-buffer b (set-buffer-modified-p nil)) (kill-buffer b)))"
                     " (setq eemacs-has-panels eemacs--test-panels) (eemacs-set-profile (if eemacs--test-profile 'beginner 'emacs) 'pc))");
    }
    {
        std::printf("engine: starting and quitting do no more than they must (extensions without package.el, the recent list only when it changed)\n");
        const auto elpa = dir / "elpa-fast";
        std::filesystem::create_directories(elpa / "fakepkg-0.9");
        std::filesystem::create_directories(elpa / "fakepkg-1.10");
        std::ofstream(elpa / "fakepkg-0.9" / "fakepkg-autoloads.el") << ";;; fakepkg-autoloads.el  -*- lexical-binding: t -*-\n(setq eemacs--test-fake 'old)\n";
        std::ofstream(elpa / "fakepkg-1.10" / "fakepkg-autoloads.el") << ";;; fakepkg-autoloads.el  -*- lexical-binding: t -*-\n(setq eemacs--test-fake 'new)\n";
        // the newest version's autoloads are read and its folder is on the load path
        const std::string activated =
            e.eval("(let ((dir \"" + elpa.string() + "\") (load-path load-path))"
                     "  (setq eemacs--test-fake nil)"
                     "  (eemacs-ext--read-autoloads dir)"
                     "  (list eemacs--test-fake (and (member (expand-file-name \"fakepkg-1.10\" dir) load-path) t)"
                     "        (and (member (expand-file-name \"fakepkg-0.9\" dir) load-path) t)))");
        if (activated != "(new t nil)") std::printf("  got %s\n", activated.c_str());
        CHECK(activated == "(new t nil)");
        // the list of recent files: written when it changed, and only then
        const auto recent = dir / "recent-fast";
        CHECK(e.eval("(progn (require 'recentf) (advice-add 'recentf-save-list :around #'eemacs--recentf-save)"
                     " (let ((recentf-save-file \"" + recent.string() + "\") (recentf-list (list \"/tmp/a.txt\"))"
                     "       (eemacs--recentf-saved (list \"/tmp/a.txt\")) (inhibit-message t))"
                     "   (recentf-save-list)"
                     "   (let ((untouched (not (file-exists-p recentf-save-file))))"
                     "     (push \"/tmp/b-\u00e9.txt\" recentf-list)"
                     "     (recentf-save-list)"
                     "     (list untouched (file-exists-p recentf-save-file) (equal recentf-list eemacs--recentf-saved)"
                     "           (with-temp-buffer (insert-file-contents recentf-save-file) (and (search-forward \"b-\u00e9.txt\" nil t) t))))))") ==
              "(t t t t)");
        // a beginner's file is on screen before git is asked about it; Emacs Mode asks as Emacs does
        CHECK(e.eval("(list (and (memq 'eemacs--vc-refresh (default-value 'find-file-hook)) t)"
                     "      (and (memq 'vc-refresh-state (default-value 'find-file-hook)) t))") == "(t nil)");
    }
    {
        std::printf("engine: Find in Project is a tab: live matches a file, a folder of its own, replacing what is listed\n");
        const auto root = dir / "find-page";
        std::filesystem::create_directories(root / ".git");
        std::filesystem::create_directories(root / "sub");
        std::ofstream(root / "a.txt") << "one $x\n  na\u00efve needle, Needle\n";
        std::ofstream(root / "sub" / "b.txt") << "needle at the end";   // no newline: replacing must not add one
        std::ofstream(root / "sub" / "c.md") << "no match\n";
        if (unprint(e.eval("(or (executable-find \"rg\") \"\")")).empty()) std::printf("  skipped: no ripgrep\n");
        else {
            (void)e.eval("(progn (setq eemacs--test-profile eemacs-beginner eemacs--test-panels eemacs-has-panels) (eemacs-set-profile 'beginner 'pc)"
                         " (setq eemacs-has-panels t) (find-file \"" + (root / "a.txt").string() + "\"))");
            const auto until = [&](auto&& pred) {
                for (int i = 0; i < 200; ++i) {
                    (void)e.eval("(sit-for 0.02)");
                    e.wait_idle();
                    if (const auto s = e.snapshot(); s->find_page && pred(*s->find_page)) return true;
                }
                return false;
            };
            (void)e.eval("(eemacs-search-project)");
            CHECK(e.wait_for(e.type("needle")));
            CHECK(until([](const auto& p) { return p.query == "needle" && p.rows && p.rows->size() == 4 && p.note == "3 matches in 2 files"; }) ||
                  (std::printf("  got %s\n", e.eval("(list eemacs-find-page--fields eemacs-find-page--rows eemacs-find-page--note)").c_str()), false));
            auto s = e.snapshot();
            CHECK(shown(*s) && shown(*s)->name == "Find in Project");
            if (s->find_page && s->find_page->rows && s->find_page->rows->size() == 4) {
                const auto& r = *s->find_page->rows;
                // a file, then its lines: without the indentation, the places counted in characters
                CHECK(r[0].file && r[0].text == "a.txt" && r[0].detail == "2" && !r[1].file && r[1].detail == "2" && r[1].text == "na\u00efve needle, Needle");
                CHECK(r[1].spans.size() == 2 && r[1].spans[0] == std::pair(6, 12) && r[1].spans[1] == std::pair(14, 20));
                CHECK(r[2].file && r[2].text == "sub/b.txt" && s->find_page->selected == 1);
            }
            // Alt+C: only as it is typed
            CHECK(e.wait_for(e.send(eemacs::core::Key{.ch = U'c', .meta = true})));
            CHECK(until([](const auto& p) { return p.match_case && p.note == "2 matches in 2 files"; }));
            // a folder folded away keeps its row
            (void)e.eval("(eemacs-find-page-fold 0)");
            CHECK(until([](const auto& p) { return p.rows && p.rows->size() == 3 && (*p.rows)[0].closed; }));
            (void)e.eval("(eemacs-find-page-fold 0)");
            // Enter opens the match, selected
            (void)e.eval("(setq eemacs-find-page--selected 1)");
            CHECK(e.wait_for(e.send(eemacs::core::Key{.name = "return"})));
            CHECK(e.eval("(list (buffer-name) (line-number-at-pos) (buffer-substring-no-properties (region-beginning) (region-end)))") == "(\"a.txt\" 2 \"needle\")");
            // in one folder, replacing: only there, and "$x" is just text
            (void)e.eval("(progn (deactivate-mark) (eemacs-find-in-folder \"" + (root / "sub").string() + "\"))");
            CHECK(until([](const auto& p) { return p.scope == "sub" && p.note == "1 match in 1 file"; }));
            (void)e.eval("(eemacs-find-page-toggle 'replace)");
            CHECK(e.wait_for(e.type("$x")));
            (void)e.eval("(eemacs-find-page-replace)");
            const auto read = [](const std::filesystem::path& p) { std::ifstream in(p); return std::string((std::istreambuf_iterator<char>(in)), {}); };
            CHECK(read(root / "sub" / "b.txt") == "$x at the end" && read(root / "a.txt").contains("needle, Needle"));
            (void)e.eval("(eemacs-undo-project-replace)");
            CHECK(read(root / "sub" / "b.txt") == "needle at the end");
            // the panel's files: a copy beside it, a copy and a move into a folder
            const auto q = [](const std::filesystem::path& p) { return "\"" + p.string() + "\""; };
            (void)e.eval("(progn (eemacs-panel-duplicate-file " + q(root / "sub" / "c.md") + ") (eemacs-panel-duplicate-file " + q(root / "sub" / "c.md") +
                         ") (eemacs-panel-paste-file " + q(root / "sub" / "c.md") + " " + q(root) + " nil) (eemacs-panel-paste-file " + q(root / "sub" / "b.txt") + " " + q(root) + " t))");
            CHECK(std::filesystem::exists(root / "sub" / "c copy.md") && std::filesystem::exists(root / "sub" / "c copy 2.md") &&
                  std::filesystem::exists(root / "c.md") && std::filesystem::exists(root / "sub" / "c.md"));
            CHECK(std::filesystem::exists(root / "b.txt") && !std::filesystem::exists(root / "sub" / "b.txt"));
            // the start page: asked for, a tab like any other; shown for want of anything else, gone when there is
            (void)e.eval("(progn (find-file " + q(root / "a.txt") + ") (eemacs-welcome t))");
            e.wait_idle();
            const auto tabs = [&] { return e.eval("(progn (eemacs--frame-state) (and (member \"Welcome\" (mapcar #'buffer-name (eemacs--pane-list (eemacs--pane)))) t))"); };
            CHECK(tabs() == "t");
            (void)e.eval("(find-file " + q(root / "a.txt") + ")");
            CHECK(tabs() == "t");
            (void)e.eval("(progn (kill-buffer \"Welcome\") (eemacs-welcome))");
            CHECK(tabs() == "t");
            (void)e.eval("(find-file " + q(root / "a.txt") + ")");
            CHECK(tabs() == "nil");
            (void)e.eval("(progn (dolist (b (buffer-list)) (when (and (buffer-file-name b) (string-search \"find-page\" (buffer-file-name b))) (with-current-buffer b (set-buffer-modified-p nil)) (kill-buffer b)))"
                         " (dolist (n '(\"Find in Project\" \"Welcome\")) (ignore-errors (kill-buffer n))) (setq eemacs-has-panels eemacs--test-panels)"
                         " (eemacs-set-profile (if eemacs--test-profile 'beginner 'emacs) 'pc))");
        }
    }
    {
        std::printf("engine: a right-click on the selection keeps it, beside it moves the cursor; a web page fills by columns in the theme's colours\n");
        const auto cf = dir / "ctx.txt";
        std::ofstream(cf) << "alpha beta gamma\nsecond line\n";
        (void)e.eval("(progn (find-file \"" + cf.string() + "\") (goto-char 7) (push-mark 11 t t) (setq deactivate-mark nil))");   // "beta" selected
        CHECK(e.eval("(progn (eemacs-context-menu (eemacs--window-id (selected-window)) 0 8) (setq eemacs--menu nil)"
                     " (list (region-active-p) (region-beginning) (region-end)))") == "(t 7 11)");
        CHECK(e.eval("(progn (eemacs-context-menu (eemacs--window-id (selected-window)) 1 3) (setq eemacs--menu nil)"
                     " (list (region-active-p) (point)))") == "(nil 21)");
        // what a frontend sends for a right press, whether Lisp or it draws the menu
        const int wid = std::atoi(e.eval("(eemacs--window-id (selected-window))").c_str());
        for (const bool lisp_menu : {false, true}) {
            (void)e.eval("(progn (goto-char 7) (push-mark 11 t t) (setq deactivate-mark nil))");
            CHECK(e.wait_for(e.post(eemacs::core::mouse::press(wid, 0, 8, eemacs::core::mouse::Button::right, lisp_menu))));
            CHECK(e.eval("(progn (setq eemacs--menu nil) (list (region-active-p) (region-beginning) (region-end)))") == "(t 7 11)");
        }
        // vertical-motion to a column (what shr and other packages fill by): there, not at the line's start
        CHECK(e.eval("(progn (deactivate-mark) (goto-char 1)"
                     " (list (vertical-motion '(6 . 0)) (point) (vertical-motion '(3 . 1)) (point) (vertical-motion '(2.7 . -1)) (point)"
                     "       (vertical-motion '(99 . 0)) (eolp)))") == "(0 7 1 21 -1 3 0 t)");
        // the frame has the theme's colours, and is light on a light one (what shr and every defface with variants ask)
        const std::string colours = e.eval("(let ((had custom-enabled-themes) out)"
                     " (dolist (th '(modus-operandi modus-vivendi))"
                     "   (eemacs-load-theme th)"
                     "   (push (list (equal (frame-parameter nil 'background-color) (face-attribute 'default :background))"
                     "               (equal (frame-parameter nil 'foreground-color) (face-attribute 'default :foreground))"
                     "               (frame-parameter nil 'background-mode)) out))"
                     " (mapc #'disable-theme custom-enabled-themes)"
                     " (dolist (th (reverse had)) (ignore-errors (enable-theme th)))"
                     " (nreverse out))");
        if (colours != "((t t light) (t t dark))") std::printf("  got %s\n", colours.c_str());
        CHECK(colours == "((t t light) (t t dark))");
        // an init.el that has shr measure in pixels gets lines, not a word on each
        CHECK(e.eval("(progn (require 'shr) (let ((shr-use-fonts t) (shr-width 30))"
                     " (with-temp-buffer (shr-insert-document '(p nil \"one two three four five six seven eight nine ten eleven twelve\"))"
                     "   (<= (count-lines (point-min) (point-max)) 5))))") == "t");
        (void)e.eval("(progn (set-buffer-modified-p nil) (kill-buffer))");
        // narrowed: what is outside isn't on screen, and a click counts the whole buffer's lines
        const auto nf = dir / "narrow.txt";
        std::ofstream(nf) << "one\ntwo\nthree\nfour\nfive\n";
        (void)e.eval("(progn (find-file \"" + nf.string() + "\") (goto-char 5) (narrow-to-region 5 15))");
        e.wait_idle();
        {
            const auto s = e.snapshot();
            const auto* w = s->selected_window();
            CHECK(w && w->display && w->display->hidden(0) && !w->display->hidden(1) && !w->display->hidden(2) && !w->display->hidden(3) &&
                  w->display->hidden(4));
        }
        CHECK(e.eval("(progn (eemacs-click (eemacs--window-id (selected-window)) 2 1) (list (line-number-at-pos nil t) (char-after)))") == "(3 104)");
        CHECK(e.eval("(progn (eemacs-click (eemacs--window-id (selected-window)) 4 0) (= (point) (point-max)))") == "t");
        (void)e.eval("(progn (widen) (set-buffer-modified-p nil) (kill-buffer))");
        // the games open on a display that draws pictures: their squares, how many millimetres high it is
        CHECK(e.eval("(cl-letf (((symbol-function 'eemacs--images-p) (lambda (&rest _) t)) ((symbol-function 'display-images-p) (lambda (&rest _) t))"
                     "           ((symbol-function 'eemacs--cell-pixels) (lambda () '(8.4 . 22.0))))"
                     "  (let ((ok (list (and (numberp (display-mm-height)) (> (length (defined-colors)) 100)))))"
                     "    (dolist (g '(tetris snake pong) ok)"
                     "      (push (condition-case err (progn (funcall g) (prog1 (and (eq gamegrid-display-mode 'glyph) (> (buffer-size) 200)"
                     "                                                               (eq 'image (car-safe (aref gamegrid-display-table 1))))"
                     "                                         (gamegrid-kill-timer) (let ((kill-buffer-hook nil)) (kill-buffer)))) (error err)) ok))))") ==
              "(t t t t)");
        // a line shown as another line, newline and all (Info's headings): one row, the next line its own
        CHECK(e.eval("(with-temp-buffer (insert \"File: x\\n\\nbody\\n\") (overlay-put (make-overlay 1 9) 'display (propertize \"Top\\n\" 'face 'bold))"
                     " (switch-to-buffer (current-buffer)) (prog1 (format \"%S\" (eemacs--window-display (selected-window))) (switch-to-buffer (other-buffer))))") ==
              "\"((1 8 \\\"Top\\\" bold))\"");
        // what Emacs's own reports read
        CHECK(e.eval("(let ((g (garbage-collect))) (list (> (nth 2 (assq 'conses g)) 1000) (numberp (nth 1 (assq 'vector-slots g))) (file-directory-p exec-directory)))") == "(t t t)");
        // what isn't text to edit gets no line numbers, guides or whitespace marks
        for (const std::string& open : {"(dired \"" + dir.string() + "\")", std::string("(customize-group 'recentf)"), std::string("(calendar)")}) {
            (void)e.eval("(progn " + open + " nil)");
            e.wait_idle();
            const auto* app = shown(*e.snapshot());
            CHECK(app && app->special && app->no_trailing);
            (void)e.eval("(progn (delete-other-windows) (set-buffer-modified-p nil) (kill-buffer))");
        }
        const auto page = dir / "page.html";
        std::ofstream(page) << "<html><body bgcolor=\"#ffffff\" text=\"#000000\"><p>one two three four five six seven eight nine ten "
                               "<a href=\"http://example.com/\">a link</a> and <b>bold</b> words.</p></body></html>";
        const std::string shown_page =
            e.eval("(progn (require 'eww) (eww-open-file \"" + page.string() + "\")"
                   " (with-current-buffer (window-buffer (selected-window))"
                   "   (list shr-use-fonts shr-use-colors major-mode"
                   "         (string-trim (buffer-substring-no-properties (point-min) (point-max)))"
                   // no colour of the page's on any of its text
                   "         (let ((p (point-min)) painted)"
                   "           (while (< p (point-max))"
                   "             (let ((f (get-text-property p 'face)))"
                   "               (when (and (consp f) (or (plist-get f :background) (seq-some (lambda (x) (and (consp x) (plist-get x :background))) f)))"
                   "                 (setq painted t)))"
                   "             (setq p (or (next-single-property-change p 'face) (point-max))))"
                   "           painted))))");
        if (shown_page.find("one two three four five six seven eight nine ten a link and bold words.") == std::string::npos)
            std::printf("  got %s\n", shown_page.c_str());
        CHECK(shown_page == "(nil nil eww-mode \"one two three four five six seven eight nine ten a link and bold words.\" nil)");
        (void)e.eval("(kill-buffer)");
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
        CHECK(e.wait_for(e.type("(")));          // right before a word a bracket stays alone, as in Zed
        CHECK(text() == "alpha\nZ(mma\n");
        (void)e.eval("(end-of-line)");
        CHECK(e.wait_for(e.type("[")));          // elsewhere brackets pair
        CHECK(text() == "alpha\nZ(mma[]\n");
        CHECK(e.wait_for(e.send(ctrl('s'))));    // save
        CHECK(slurp(zf) == "alpha\nZ(mma[]\n" && !shown(*e.snapshot())->modified);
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
        CHECK(e.eval("(key-binding (kbd \"C-a\"))") == "eemacs-row-start");   // (the first letter, then the edge)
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
        CHECK(s->selected_window() && s->selected_window()->more_cursors == 3);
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
        // a whole name selected: its other uses, never the same letters in a longer name
        (void)e.eval("(progn (eemacs-mc-clear) (erase-buffer) (insert \"foo food foo_ foo\\n\") (goto-char 2))");
        for (int i = 0; i < 3; ++i) e.send(ctrl('d'));
        CHECK(e.wait_for(e.type("z")));
        CHECK(text() == "z food foo_ z\n");
        CHECK(e.wait_for(esc()));
        // part of a name selected: wherever those letters are
        (void)e.eval("(progn (erase-buffer) (insert \"foo food foo_ foo\\n\") (goto-char 3) (push-mark 1 t t) (setq deactivate-mark nil))");
        e.send(ctrl('d'));
        CHECK(e.wait_for(e.type("b")));
        CHECK(text() == "bo bod foo_ foo\n");
        CHECK(e.wait_for(esc()));
        // and what is marked as its occurrences is the same
        const std::string count = " (setq deactivate-mark nil) (let ((n 0)) (dolist (o (eemacs--window-overlays (selected-window)) n)"
                                  " (when (eq (nth 2 o) 'occurrence) (setq n (1+ n))))))";
        CHECK(e.eval("(progn (erase-buffer) (insert \"foo food foo_ foo\\n\") (goto-char 4) (push-mark 1 t t)" + count) == "1");
        CHECK(e.eval("(progn (goto-char 3) (push-mark 1 t t)" + count) == "3");
        // a search's matches outside the window: every one, for the scroll bar and the minimap
        CHECK(e.eval("(progn (require 'isearch) (let ((isearch-mode t) (isearch-lazy-count t) (isearch-string \"oo\") (isearch-regexp nil)"
                     " (isearch-lazy-highlight-forward t) (isearch-lazy-count-hash (make-hash-table)))"
                     " (puthash 4 1 isearch-lazy-count-hash) (puthash 18 2 isearch-lazy-count-hash)"
                     " (eemacs--find-marks 1 10)))") == "((16 18 search))");
        // Alt+Shift+drag: a box, a cursor on each of its lines (a short line's at its end)
        (void)e.eval("(progn (erase-buffer) (insert \"abcdef\\nab\\nabcdef\\n\") (eemacs-mc-column " + std::to_string(id) + " 0 2 2 4) (setq deactivate-mark nil))");
        CHECK(e.eval("(length eemacs-mc--cursors)") == "2");
        CHECK(e.wait_for(e.type("X")));
        CHECK(text() == "abXef\nabX\nabXef\n");
        CHECK(e.wait_for(esc()));
        // bracket colours: Lisp says how deep the window's first line begins (strings are text)
        (void)e.eval("(progn (erase-buffer) (insert \"f(a, \\\"(\\\", {\\n  b[\\n1]})\\n\") (set-window-start (selected-window) (point-min)))");
        CHECK(e.eval("(eemacs--bracket-depth (selected-window))") == "nil");   // off until asked for
        CHECK(e.eval("(let ((eemacs-bracket-colors t)) (eemacs--bracket-depth (selected-window)))") == "0");
        CHECK(e.eval("(let ((eemacs-bracket-colors t)) (set-window-start (selected-window) (progn (goto-char (point-min)) (forward-line 2) (point)))"
                     " (eemacs--bracket-depth (selected-window)))") == "3");
        // a letter on a page that takes no typing says nothing; a chord says it isn't a shortcut
        CHECK(e.eval("(progn (message nil) (cl-letf (((symbol-function 'this-command-keys-vector) (lambda () [?t]))) (undefined))"
                     " (current-message))") == "nil");
        CHECK(e.eval("(progn (message nil) (cl-letf (((symbol-function 'this-command-keys-vector) (lambda () (kbd \"M-u\")))) (undefined))"
                     " (string-prefix-p \"Alt+U isn\" (current-message)))") == "t");
        // find and replace in one bar: Ctrl+H, what to find, Tab, what replaces it
        const auto named = [](const char* n, bool c = false, bool m = false) { return eemacs::core::Key{.name = n, .ctrl = c, .meta = m}; };
        (void)e.eval("(progn (deactivate-mark) (erase-buffer) (insert \"cat hat\\ncat bat\\ncat rat\\n\") (goto-char 1))");
        e.send(ctrl('h'));
        CHECK(e.wait_for(e.type("cat")));
        {
            const auto f = e.snapshot()->find;
            CHECK(f && f->replace && !f->replace_active && f->query == "cat" && !f->asking && !f->in_selection);
        }
        e.send(named("tab"));
        CHECK(e.wait_for(e.type("dog")));
        {
            const auto f = e.snapshot()->find;
            CHECK(f && f->replace && *f->replace == "dog" && f->replace_active && f->query == "cat");
        }
        CHECK(e.wait_for(e.send(named("return"))));   // this match, and on to the next
        CHECK(text() == "dog hat\ncat bat\ncat rat\n");
        CHECK(e.eval("(and isearch-mode (line-number-at-pos))") == "2");
        CHECK(e.wait_for(e.send(named("return", true, true))));   // every one that is left
        CHECK(text() == "dog hat\ndog bat\ndog rat\n");
        {
            const auto f = e.snapshot()->find;
            CHECK(f && f->note == "2 replaced");
        }
        CHECK(e.wait_for(esc()));
        CHECK(!e.snapshot()->find && e.eval("(list eemacs--find-replace eemacs--find-in)") == "(nil nil)");
        // with lines selected, only in them; a pattern's groups go into what replaces it
        (void)e.eval("(progn (erase-buffer) (insert \"a1 a2\\na3 a4\\na5 a6\\n\") (goto-char 7) (push-mark 13 t t) (setq deactivate-mark nil))");
        CHECK(e.wait_for(e.send(ctrl('h'))));
        CHECK(e.snapshot()->find && e.snapshot()->find->in_selection);
        (void)e.eval("(eemacs-find-option 'regexp)");
        CHECK(e.wait_for(e.type("a(")));
        {
            const auto f = e.snapshot()->find;
            CHECK(f && f->note == "Unterminated group");
        }
        CHECK(e.wait_for(e.type("[0-9])")));
        e.send(named("tab"));
        CHECK(e.wait_for(e.type("b$1")));
        CHECK(e.wait_for(e.send(named("return", true, true))));
        CHECK(text() == "a1 a2\nb3 b4\na5 a6\n");
        CHECK(e.wait_for(esc()));
        CHECK(e.eval("(local-variable-p 'isearch-filter-predicate)") == "nil");
        (void)e.eval("(deactivate-mark)");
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
        bool dodged = false;
        for (int tries = 0; tries < 5 && !dodged; ++tries) {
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
            const bool aside = aborts() > ab0;   // the collection did
            CHECK(e.wait_idle(10));
            CHECK(idle_gcs() > idle1);        // and was paid at a later idle point
            const double gc_ms = (std::strtod(e.eval("gc-elapsed").c_str(), nullptr) - el0) * 1e3;
            std::printf("  the collection it dodged took %.1f ms\n", gc_ms);
            // The key didn't wait for it: a fraction of the collection.  One key can wait
            // for the scheduler instead (ctest runs suites in parallel): the best of five.
            dodged = aside && key_ms < 5 && key_ms < gc_ms / 4;
        }
        CHECK(dodged);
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
                     " \" \" (propertize \"hl\" 'face '(:background \"#123456\")) \" plain \""
                     // a language server's tokens, over the grammar's faces
                     " (propertize \"Shape\" 'face '(eglot-semantic-declaration eglot-semantic-class font-lock-function-name-face)) \" \""
                     " (propertize \"skipped\" 'face '(eglot-semantic-comment font-lock-keyword-face)) \" \""
                     " (propertize \"bare\" 'face 'eglot-semantic-comment) \" \""
                     " (propertize \"note\" 'face '(eglot-semantic-comment font-lock-comment-face)))"
                     " (goto-char 1))");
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
        // what the server says a name is decides its class, and the theme
        // colours it; code the compiler skips keeps its class, dimmed
        using S = eemacs::core::Syntax;
        auto span = [&](std::string_view word) -> std::optional<eemacs::core::SyntaxSpan> {
            if (!b) return std::nullopt;
            const auto text = b->doc.line(0);
            for (const auto& sp : b->doc.syntax(0))
                if (text.substr(sp.beg, sp.end - sp.beg) == word) return sp;
            return std::nullopt;
        };
        CHECK(span("Shape") && span("Shape")->syntax == S::type && span("Shape")->face == 0);
        CHECK(span("skipped") && span("skipped")->syntax == S::keyword);
        CHECK(style("skipped") && style("skipped")->dim && !style("skipped")->has_fg);
        CHECK(span("bare") && span("bare")->syntax == S::text && style("bare") && style("bare")->dim);
        CHECK(span("note") && span("note")->syntax == S::comment && span("note")->face == 0);
        (void)e.eval("(kill-buffer \"*faces*\")");
        clean();
    }
    {
        std::printf("engine: where Emacs has no mode, a server's tokens are drawn over the lexer's colours\n");
        (void)e.eval("(progn (switch-to-buffer (get-buffer-create \"over.kt\")) (erase-buffer)"
                     " (insert \"val total = \\\"a\\\" // c\\n\") (emacs-lisp-mode) (goto-char 1))");
        CHECK(e.wait_idle(10));
        {
            const auto s = e.snapshot();
            const auto* b = shown(*s);
            CHECK(b && b->doc.external_syntax());   // (a mode of Emacs's colours it)
        }
        // (a semantic tokens mode sets the defaults so, and font-lock has been here)
        (void)e.eval("(progn (eemacs-kotlin-mode) (setq-local font-lock-defaults '(nil t))"
                     " (with-silent-modifications (put-text-property (point-min) (point-max) 'fontified t)"
                     "   (put-text-property 5 10 'face '(eglot-semantic-class))))");
        CHECK(e.wait_idle(10));
        const auto s = e.snapshot();
        const auto* b = shown(*s);
        using S = eemacs::core::Syntax;
        auto kind = [&](std::string_view word) {
            if (!b) return S::text;
            const auto text = b->doc.line(0);
            for (const auto& sp : b->doc.syntax(0))
                if (text.substr(sp.beg, sp.end - sp.beg) == word) return sp.syntax;
            return S::text;
        };
        CHECK(b && b->doc.lang() == eemacs::core::Lang::kotlin && !b->doc.external_syntax());
        CHECK(kind("val") == S::keyword && kind("total") == S::type && kind("\"a\"") == S::string && kind("// c") == S::comment);
        (void)e.eval("(kill-buffer \"over.kt\")");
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
        // the best of five batches: what the code costs, not what else the machine is doing
        const double fs = std::strtod(e.eval("(let ((best 1.0)) (dotimes (_ 5) (setq best (min best (/ (car (benchmark-run 200 (eemacs--frame-state))) 200)))) best)").c_str(), nullptr);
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
        // a code menu item with no server left: a plain sentence; a server's own error stays one
        CHECK(e.eval("(progn (require 'eglot) (condition-case err (eglot--current-server-or-lose) (error (eemacs--refusal err))))") ==
              "\"The language server isn't running for this file\"");
        CHECK(e.eval("(condition-case err (jsonrpc-error \"boom\") (error (eemacs--refusal err)))") == "nil");
        // a change that was announced and never made (capitals of capitals) is not sent to the server
        CHECK(e.eval("(with-temp-buffer (insert \"abc\") (setq-local eglot--recent-changes"
                     " (list (list '(:line 0 :character 0) '(:line 0 :character 3) (cons 1 (point-min-marker)) (cons 4 (point-max-marker)))"
                     "       (list '(:line 0 :character 0) '(:line 0 :character 1) 1 \"a\")))"
                     " (eemacs--eglot-only-made-changes) (list (length eglot--recent-changes) (nth 2 (car eglot--recent-changes))))") == "(1 1)");
        CHECK(e.eval("(advice-member-p 'eemacs--eglot-only-made-changes 'eglot--signal-textDocument/didChange)") != "nil");
        // keys typed after a command asked the frame for something of its own (Choose Theme)
        // wait for what the frame opens: they are its answer, not text for the file
        (void)e.eval("(progn (setq eemacs--frontend-answered (car eemacs--frontend-request) eemacs--test-got nil)"
                     " (global-set-key (kbd \"<f5>\") (lambda () (interactive) (eemacs--run-in-frontend \"test\"))))");
        (void)e.keys("<f5>");
        (void)e.type("ab");
        (void)e.post("(setq eemacs--frontend-answering t)");   // as the frame does when it sees the request
        (void)e.post("(setq eemacs--test-got (read-string \"? \"))");
        (void)e.post("(setq eemacs--frontend-answering nil eemacs--frontend-answered (car eemacs--frontend-request))");
        CHECK(e.wait_for(e.keys("RET")));
        CHECK(e.eval("eemacs--test-got") == "\"ab\"");
        // ...and nothing else jumps the queue: a job that is not the frame's answer runs after the keys before it
        (void)e.eval("(with-current-buffer (get-buffer-create \"*held*\") (erase-buffer) (switch-to-buffer (current-buffer)))");
        (void)e.keys("<f5>");
        (void)e.type("xy");
        (void)e.post("(setq eemacs--test-got (buffer-string))");
        CHECK(e.wait_for(e.post("(setq eemacs--frontend-answered (car eemacs--frontend-request))"), 5));
        CHECK(e.eval("eemacs--test-got") == "\"xy\"");
        (void)e.eval("(progn (setq eemacs--frontend-answered nil) (global-unset-key (kbd \"<f5>\")) (kill-buffer \"*held*\"))");
        // a language Emacs has no mode for: its comments, and new lines indented by its brackets
        CHECK(e.eval("(with-temp-buffer (let ((buffer-file-name \"/tmp/a.kt\")) (delay-mode-hooks (set-auto-mode)) (list major-mode comment-start)))") ==
              "(eemacs-kotlin-mode \"// \")");
        CHECK(e.eval("(with-temp-buffer (eemacs-kotlin-mode) (setq-local standard-indent 4) (insert \"fun f() {\\n\") (indent-according-to-mode) (current-column))") == "4");
        CHECK(e.eval("(with-temp-buffer (eemacs-kotlin-mode) (insert \"fun f() {\\n    g()\\n    }\") (indent-according-to-mode) (current-indentation))") == "0");
        CHECK(e.eval("(with-temp-buffer (eemacs-kotlin-mode) (insert \"  foo(a,\\n      b)\\n\") (indent-according-to-mode) (current-column))") == "2");
        // (a line with text on it stays where its writer put it)
        CHECK(e.eval("(with-temp-buffer (eemacs-haskell-mode) (insert \"f x =\\n    y\") (indent-according-to-mode) (current-indentation))") == "4");
        CHECK(e.eval("(with-temp-buffer (eemacs-ocaml-mode) (insert \"x\\n\") (goto-char 1) (setq buffer-file-name \"/tmp/a.ml\") (eemacs-comment)"
                     " (prog1 (buffer-string) (setq buffer-file-name nil) (set-buffer-modified-p nil)))") == "\"(* x *)\n\"");
        CHECK(e.eval("(mapcar (lambda (n) (with-temp-buffer (let ((buffer-file-name n)) (delay-mode-hooks (set-auto-mode)) major-mode)))"
                     " '(\"/tmp/a.mm\" \"/tmp/a.ml\" \"/tmp/x.service\" \"/tmp/a.ms\" \"/tmp/Jenkinsfile\" \"/tmp/a.conf.j2\"))") ==
              "(objc-mode eemacs-ocaml-mode conf-unix-mode nroff-mode eemacs-groovy-mode conf-mode)");
        // every one of them is a language the lexer knows by that id, and each of its files is that language's
        CHECK(e.eval("(let (bad) (pcase-dolist (`(,_ ,id ,files . ,_) eemacs--code-languages)"
                     "  (let ((as (eemacs--language-of (symbol-name id))))"
                     "    (unless as (push id bad))"
                     "    (dolist (f files)"
                     "      (unless (equal as (eemacs--language-of (if (string-prefix-p \"/\" f) (concat \"/tmp\" f) (concat \"/tmp/x.\" f))))"
                     "        (push (cons id f) bad)))))"
                     " bad)") == "nil");
        CHECK(e.eval("(list (eemacs--language-of \"/tmp/a.kt\") (eemacs--language-of \"c++\") (eemacs--language-of \"/tmp/a.thrift\") (eemacs--language-of \"/tmp/notes.txt\")"
                     " (and (member \"suspend\" (eemacs--language-words \"kotlin\")) t) (and (member \"struct\" (eemacs--language-words \"/tmp/a.thrift\")) t)"
                     " (with-temp-buffer (eemacs-kotlin-mode) eemacs--code-language)"
                     " (mapcar (lambda (n) (with-temp-buffer (let ((buffer-file-name n)) (delay-mode-hooks (set-auto-mode)) major-mode)))"
                     "  '(\"/tmp/a.jsonl\" \"/tmp/a.pgsql\" \"/tmp/Snakefile\" \"/tmp/a.luau\" \"/tmp/a.res\" \"/tmp/requirements.txt\" \"/tmp/a.sml\")))") ==
              "(\"kotlin\" \"cpp\" \"thrift\" nil t t \"kotlin\""
              " (js-json-mode sql-mode eemacs-snakemake-mode lua-mode eemacs-rescript-mode eemacs-requirements-mode eemacs-sml-mode))");
        // whether a grammar knows a keyword is asked once
        CHECK(e.eval("(let ((n 0)) (clrhash eemacs--ts-valid)"
                     " (list (eemacs--ts-valid-once (lambda (&rest _) (setq n (1+ n)) t) 'c \"q\")"
                     "       (eemacs--ts-valid-once (lambda (&rest _) (setq n (1+ n)) t) 'c \"q\")"
                     "       (eemacs--ts-valid-once (lambda (&rest _) (setq n (1+ n)) nil) 'c \"r\")"
                     "       (eemacs--ts-valid-once (lambda (&rest _) (setq n (1+ n)) t) 'c \"r\") n))") == "(t t nil nil 2)");
        // saving tidies: spaces and tabs at line ends go (the last line's too), one newline ends the file
        CHECK(e.eval("(with-temp-buffer (insert \"a  \\nb\\t\\n c \\t \\n\\n  \\nd e\\t \") (setq buffer-file-name \"/tmp/tidy.txt\")"
                     " (let ((eemacs-beginner t) (eemacs-tidy-on-save t)) (eemacs--tidy-before-save))"
                     " (prog1 (buffer-string) (setq buffer-file-name nil) (set-buffer-modified-p nil)))") == "\"a\nb\n c\n\n\nd e\n\"");
        // Format Document leaves a file nothing here has rules for
        CHECK(e.eval("(with-temp-buffer (text-mode) (insert \"a b\\n  c\\nd\\n\") (eemacs-format) (buffer-string))") == "\"a b\n  c\nd\n\"");
        // a file whose grammar is not built yet is edited in the small mode, not `fundamental-mode'
        CHECK(e.eval("(with-temp-buffer (let ((buffer-file-name \"/tmp/a.go\")) (delay-mode-hooks (set-auto-mode))"
                     " (and (memq major-mode '(go-ts-mode eemacs-go-mode)) t)))") == "t");
        // with no language server: the language's own words, where the lexer has its table
        CHECK(e.eval("(list (and (member \"def\" (eemacs--language-words \"/x/a.py\")) t) (eemacs--language-words \"/x/yarn.lock\"))") == "(t nil)");
        CHECK(e.eval("(with-temp-buffer (insert \"alpha beta\\n\") (setq buffer-file-name \"/x/a.py\")"
                     " (prog1 (let ((w (eemacs-popup--words))) (list (car w) (and (member \"lambda\" w) t)))"
                     "   (setq buffer-file-name nil)))") == "(\"beta\" t)");
        // a server is fetched without running anything of the package, into eemacs's own folder; never from a test
        CHECK(e.eval("(let ((c (eemacs--server-command '(\"x-server\" \"X\" (x-mode) npm \"x-pkg\"))))"
                     " (list (car c) (and (member \"--ignore-scripts\" c) t) (car (last c)) (and (member (eemacs--server-dir) c) t)))") ==
              "(\"npm\" t \"x-pkg\" t)");
        CHECK(e.eval("(let ((c (eemacs--server-command (assoc \"lua-language-server\" eemacs--server-recipes))))"
                     " (list (car c) (and (member \"LuaLS/lua-language-server\" c) t) (seq-some (lambda (a) (string-match-p \"%[AX]\" a)) (nthcdr 3 c))))") ==
              "(\"sh\" t nil)");
        // the code in a Markdown file's fence is coloured as its language: a comment in it is no heading
        CHECK(e.eval("(eemacs--lex \"python\" \"x = 1 # \u00e9\\ndef f\")") == "((2 3 . 8) (4 5 . 4) (6 9 . 6) (10 13 . 1) (14 15 . 3))");
        CHECK(e.eval("(list (eemacs--lex \"nonsense\" \"a\") (eemacs--lex \"kt\" \"\"))") == "(nil nil)");
        CHECK(e.eval("(with-temp-buffer (insert \"# T\\n```python\\ndef f(): # c\\n    return None\\n```\\n# U `x`\\n~~~\\n# plain\\n\")"
                     " (eemacs-markdown-mode) (font-lock-ensure)"
                     " (mapcar (lambda (s) (goto-char (point-min)) (search-forward s) (get-text-property (match-beginning 0) 'face))"
                     "  '(\"# T\" \"def\" \"f(\" \"# c\" \"None\" \"# U\" \"# plain\")))") ==
              "((bold font-lock-keyword-face) font-lock-keyword-face font-lock-function-name-face font-lock-comment-face"
              " font-lock-constant-face (bold font-lock-keyword-face) nil)");
        // a page's style sheet is marked as CSS without losing that it is coloured (it was coloured again, alone,
        // from the middle of its line: the <style> before it went plain)
        CHECK(e.eval("(with-temp-buffer (insert \"<p>\\n  <style>a { color: red }\\n  b { top: 0 }\\n  </style>\\n</p>\\n\") (mhtml-mode)"
                     " (put-text-property (point-min) (point-max) 'fontified t)"
                     " (syntax-propertize (point-max))"
                     " (goto-char (point-min)) (search-forward \"color\")"
                     " (list (get-text-property (point) 'fontified) (and (get-text-property (point) 'mhtml-submode) t)"
                     "  (text-property-any (point-min) (point-max) 'fontified nil)))") == "(t t nil)");
        // a script, a script of JSON and a style sheet that each take one line are coloured as what they are,
        // and the tags around them as tags
        CHECK(e.eval("(with-temp-buffer (insert \"<script>const a = true;</script>\\n\""
                     " \"<script type=\\\"application/ld+json\\\">{\\\"k\\\": null}</script>\\n<style>a { color: red; }</style>\\n\")"
                     " (mhtml-mode) (font-lock-ensure)"
                     " (append (mapcar (lambda (s) (goto-char (point-min)) (search-forward s) (get-text-property (match-beginning 0) 'face))"
                     "          '(\"const\" \"true\" \"script>\\n\" \"null\" \"color\" \"style>\\n\"))"
                     "  (mapcar (lambda (s) (goto-char (point-min)) (search-forward s)"
                     "            (mhtml--submode-name (get-text-property (match-beginning 0) 'mhtml-submode)))"
                     "          '(\"const\" \"null\" \"color\"))))") ==
              "(font-lock-keyword-face font-lock-constant-face font-lock-function-name-face font-lock-constant-face css-property"
              " font-lock-function-name-face \"JS\" \"JSON\" \"CSS\")");
        // every recipe makes a whole command (no sign left for the computer's kind), and the release that is
        // on its maker's own site is asked for by its version; a tool this computer lacks is mentioned once
        CHECK(e.eval("(let (bad) (dolist (r eemacs--server-recipes)"
                     "  (let ((c (eemacs--server-command r)))"
                     "    (unless (and (or (consp c) (eq (nth 3 r) 'sdk)) (seq-every-p #'stringp c)"
                     "                 (not (seq-some (lambda (a) (string-match-p \"%[A-Z]\" a)) (if (equal (car c) \"sh\") (nthcdr 3 c) c))))"
                     "      (push (car r) bad))))"
                     " (list bad (length eemacs--server-recipes)"
                     "  (car (last (eemacs--server-command (assoc \"terraform-ls\" eemacs--server-recipes)) 3))))") ==
              "(nil 91 \"https://releases.hashicorp.com/terraform-ls/{v}/terraform-ls_{v}_linux_amd64.zip\")");
        CHECK(e.eval("(let ((eemacs--server-said 'unread)) (list (eemacs--server-said-p \"Xlang\") (and (eemacs--server-said-p \"Xlang\") t)"
                     " (let ((eemacs--server-said 'unread)) (and (eemacs--server-said-p \"Xlang\") t))"
                     " (progn (delete-file (expand-file-name \"mentioned\" (eemacs--server-dir))) nil)))") == "(nil t t nil)");
        // package.json is completed against its schema, unless the project says what its servers are told
        CHECK(e.eval("(progn (require 'eglot) (and (plist-get (plist-get (default-value 'eglot-workspace-configuration) :json) :schemas) t))") == "t");
        // what a recipe fetches is what one of its modes runs (a server nothing starts is a download for nothing),
        // and CMake's is started the way it reads its arguments
        CHECK(e.eval("(let (bad) (dolist (r eemacs--server-recipes)"
                     "  (let ((name (regexp-quote (prin1-to-string (car r)))) hit)"
                     "    (dolist (e eglot-server-programs)"
                     "      (let* ((k (car e)) (modes (mapcar (lambda (x) (if (consp x) (car x) x))"
                     "                (cond ((symbolp k) (list k)) ((keywordp (cadr k)) (list (car k))) (t k)))))"
                     "        (when (and (seq-intersection modes (nth 2 r))"
                     "                   (or (functionp (cdr e)) (string-match-p name (prin1-to-string (cdr e)))))"
                     "          (setq hit t))))"
                     "    (unless hit (push (car r) bad))))"
                     " (list bad (and (string-match-p (regexp-quote \"(\\\"neocmakelsp\\\" \\\"stdio\\\")\") (prin1-to-string eglot-server-programs)) t)))") ==
              "(nil t)");
        // zls is asked for by the zig that is here, and as the latest only with none; a server that is no use
        // without its language says what to install, and so does one that only comes with it
        CHECK(e.eval("(cl-flet ((pick (mode &rest have) (cl-letf (((symbol-function 'executable-find) (lambda (p &rest _) (car (member p have))))"
                     "                                             ((symbol-function 'eemacs--server-linux-p) #'always))"
                     "                    (with-temp-buffer (setq major-mode mode) (let ((r (eemacs--server-recipe))) (if (car r) (list (car r) (nth 3 r)) (nthcdr 1 r)))))))"
                     " (list (pick 'eemacs-zig-mode \"curl\" \"zig\") (pick 'eemacs-zig-mode \"curl\") (pick 'java-mode \"curl\" \"python3\")"
                     "  (pick 'java-mode \"curl\" \"python3\" \"java\") (car (pick 'eemacs-dart-mode \"curl\")) (pick 'eemacs-vue-mode \"npm\")))") ==
              "((\"zls\" zig) (\"zls\" github) (\"Java\" \"Java (21 or newer)\" \"eemacs fetches the rest itself\")"
              " (\"jdtls\" github) \"Dart\" (\"vue-language-server\" vue))");
        // the server in the project's node_modules is the one started, and its .venv's Python the one told of
        CHECK(e.eval("(let* ((root (file-name-as-directory (make-temp-file \"eemacs-own\" t))) (default-directory (concat root \"src/\")))"
                     " (dolist (f '(\"src/a\" \"node_modules/.bin/svelteserver\" \".venv/bin/python\"))"
                     "   (make-directory (file-name-directory (concat root f)) t) (write-region \"\" nil (concat root f) nil 'silent))"
                     " (prog1 (list (equal (nth 3 (eemacs--own-contact (list 1 2 3 (list \"svelteserver\" \"--stdio\") 5)))"
                     "                     (list (concat root \"node_modules/.bin/svelteserver\") \"--stdio\"))"
                     "              (nth 3 (eemacs--own-contact (list 1 2 3 (list \"gopls\") 5)))"
                     "              (equal (eemacs--project-python) (concat root \".venv/bin/python\")))"
                     "   (delete-directory root t)))") == "(t (\"gopls\") t)");
        CHECK(e.eval("(with-temp-buffer (setq buffer-file-name \"/tmp/a.py\") (python-mode) (eemacs--server-wanted)"
                     " (prog1 (list eemacs--server-queue (process-live-p eemacs--server-process)) (setq buffer-file-name nil)))") == "(nil nil)");
        // the pyright eemacs fetched once gives way to what renames imports; one's own stays
        CHECK(e.eval("(mapcar (lambda (at) (cl-letf (((symbol-function 'executable-find) (lambda (p &rest _) p)))"
                     "                    (and (eemacs--server-outgrown-p (and at (expand-file-name \"pyright-langserver\" at))) t)))"
                     " (list (expand-file-name \"node_modules/.bin\" (eemacs--server-dir)) \"/usr/bin\" nil))") == "(t nil nil)");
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
        // the Lisp that describes the frame runs once per keystroke: budget 100 us (the best of many short runs:
        // on a busy machine every run longer than the scheduler's slice was interrupted, and timed somebody else)
        const double fs = std::strtod(e.eval("(let ((best 1.0)) (dotimes (_ 60) (setq best (min best (/ (car (benchmark-run 16 (eemacs--frame-state))) 16)))) best)").c_str(), nullptr);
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
        std::printf("engine: many places in many files are edited in one page; a test runs alone; a project's own tasks\n");
        const auto p = dir / "many";
        std::filesystem::create_directories(p / ".vscode");
        std::ofstream(p / "a.txt") << "one\ntwo old\nthree\nfour\nfive\nsix\nseven\neight old\nnine\n";
        std::ofstream(p / "b.txt") << "old";
        std::ofstream(p / "test_a.py") << "import os\n\n\nclass TestIt:\n    def test_one(self):\n        pass\n\n    def helper(self):\n        pass\n\n\ndef test_two():\n    x = 1\n\n\nif __name__ == '__main__':\n    test_two()\n";
        std::ofstream(p / ".vscode/tasks.json") << "// ours\n{ \"tasks\": [ { \"label\": \"Lint // it\", \"command\": \"lint\", \"args\": [\"--file\", \"${relativeFile}\", \"a b\"], \"options\": {\"cwd\": \"${workspaceFolder}/sub\"}, }, ] }\n";
        const std::string at = p.string() + "/";
        (void)e.eval("(eemacs-results-show '((\"a.txt\" 2 8) (\"b.txt\" 1) (\"gone.txt\" 1)) \"" + at + "\")");
        CHECK(says(e.eval("(buffer-substring-no-properties (point-min) (point-max))"),
              "\"a.txt\none\ntwo old\nthree\nfour\n⋯ 6\nsix\nseven\neight old\nnine\n\nb.txt\nold\n\""));
        // typed in one, it is in the file's own buffer; its name can't be typed over
        CHECK(says(e.eval("(progn (goto-char (point-min)) (while (search-forward \"old\" nil t) (replace-match \"new\")) (goto-char (point-max)) (forward-char -1) (insert \" more\\nlines\")"
                     " (list (with-current-buffer \"a.txt\" (buffer-string)) (with-current-buffer \"b.txt\" (buffer-string))"
                     "  (condition-case nil (progn (goto-char (point-min)) (insert \"x\") nil) (text-read-only t)) (condition-case nil (progn (goto-char (point-min)) (delete-char 1) nil) (text-read-only t))))"),
              "(\"one\ntwo new\nthree\nfour\nfive\nsix\nseven\neight new\nnine\n\" \"new more\nlines\" t t)"));
        // changed in the file's own tab, it is changed here
        CHECK(says(e.eval("(progn (with-current-buffer \"a.txt\" (goto-char (point-min)) (insert \"zero \")) (eemacs-results--follow) (goto-char (point-min)) (and (search-forward \"zero one\" nil t) (buffer-modified-p)))"), "t"));
        (void)e.eval("(eemacs-save)");
        CHECK(slurp(p / "b.txt").starts_with("new more\nlines") && slurp(p / "a.txt").starts_with("zero one\ntwo new\n"));
        CHECK(says(e.eval("(list (buffer-modified-p) (buffer-modified-p (get-buffer \"a.txt\")))"), "(nil nil)"));
        // tests: the marks beside them, and what a click runs
        CHECK(says(e.eval("(with-current-buffer (find-file-noselect \"" + at + "test_a.py\") (eemacs--runnables-put) (sort (copy-sequence (eemacs--runnable-lines)) #'<))"), "(3 4 11 15)"));
        CHECK(says(e.eval("(with-current-buffer \"test_a.py\" (cl-letf (((symbol-function 'eemacs-search--root) (lambda () \"" + at + "\"))) (goto-char (point-min)) (search-forward \"pass\")"
                     " (list (nth 1 (eemacs--runnable-near)) (progn (search-forward \"x = \") (nth 1 (eemacs--runnable-near))) (nth 1 (eemacs--runnable-on 15)))))"),
              "(\"python3 -m pytest test_a.py::TestIt::test_one\" \"python3 -m pytest test_a.py::test_two\" \"python3 test_a.py\")"));
        CHECK(says(e.eval("(with-current-buffer \"test_a.py\" (eemacs--own-tasks \"" + at + "\"))"), "((\"Lint // it\" \"lint --file test_a.py a\\\\ b\" \"" + at + "sub\"))"));
        (void)e.eval("(mapc (lambda (b) (when (get-buffer b) (with-current-buffer b (set-buffer-modified-p nil)) (kill-buffer b))) '(\"Edit Results\" \"a.txt\" \"b.txt\" \"test_a.py\"))");
    }
    if (std::system("python3 -c 'import sys; sys.exit(sys.version_info < (3, 6))' 2>/dev/null") == 0) {
        std::printf("engine: a project on a server (tests/elisp/remote.el)\n");
        const auto root = std::filesystem::canonical(std::filesystem::temp_directory_path()) / ("eemacs-remote-el-" + std::to_string(::getpid()));
        std::filesystem::remove_all(root);
        std::filesystem::create_directories(root / "p/src");
        std::filesystem::create_directories(root / "p/new");
        std::ofstream(root / "p/src/main.py") << "print(1)\n";
        std::filesystem::create_symlink("main.py", root / "p/src/link.py");
        std::filesystem::copy_file(EEMACS_FAKE_SSH, root / "ssh");
        (void)!std::system(("cd " + (root / "p").string() + " && git init -q -b main . && git add -A && git -c user.name=T -c user.email=t@t commit -qm x && echo x > extra").c_str());
        const std::string bad = e.eval("(progn (setq rig-root \"" + (root / "p").string() + "\" rig-ssh \"" + (root / "ssh").string() +
                                       "\" rig-host \"box\" eemacs-remote-ssh (list rig-ssh)) (let ((eemacs-auto-eglot nil)) "
                                       "(with-temp-buffer (insert-file-contents \"" EEMACS_REMOTE_TEST "\") (let (r form (lexical-binding t)) "
                                       "(while (setq form (ignore-error end-of-file (read (current-buffer)))) (setq r (eval form t))) (princ r)))))");
        if (bad != "\"\"") std::printf("%s\n", bad.c_str());
        CHECK(bad == "\"\"");
        std::filesystem::remove_all(root);
    }
    {
        std::printf("engine: writing Markdown: lists, tables, marks, renaming a heading, what links to it\n");
        const std::string bad = e.eval("(progn (setq rig-root (file-name-as-directory (make-temp-file \"eemacs-md\" t))) (with-temp-buffer (insert-file-contents \"" EEMACS_MARKDOWN_TEST "\")"
                                       " (let (r form (lexical-binding t)) (while (setq form (ignore-error end-of-file (read (current-buffer)))) (setq r (eval form t))) (princ r))))");
        if (bad != "\"\"") std::printf("%s\n", bad.c_str());
        CHECK(bad == "\"\"");
    }
    {
        std::printf("engine: merge conflicts: found, drawn, settled, taken back\n");
        const std::string bad = e.eval("(progn (setq rig-root (file-name-as-directory (make-temp-file \"eemacs-cf\" t))) (let ((eemacs-auto-eglot nil)) (with-temp-buffer (insert-file-contents \"" EEMACS_CONFLICTS_TEST "\")"
                                       " (let (r form (lexical-binding t)) (while (setq form (ignore-error end-of-file (read (current-buffer)))) (setq r (eval form t))) (princ r)))))");
        if (bad != "\"\"") std::printf("%s\n", bad.c_str());
        CHECK(bad == "\"\"");
    }
    {
        std::printf("engine: a tag's two names, the code in a diff\n");
        const std::string bad = e.eval("(progn (setq rig-root (file-name-as-directory (make-temp-file \"eemacs-td\" t))) (let ((eemacs-auto-eglot nil)) (with-temp-buffer (insert-file-contents \"" EEMACS_TAGS_TEST "\")"
                                       " (let (r form (lexical-binding t)) (while (setq form (ignore-error end-of-file (read (current-buffer)))) (setq r (eval form t))) (princ r)))))");
        if (bad != "\"\"") std::printf("%s\n", bad.c_str());
        CHECK(bad == "\"\"");
    }
    {
        std::printf("engine: files shown as what they are: tables, notebooks, diagrams\n");
        const std::string bad = e.eval("(progn (setq rig-root (file-name-as-directory (make-temp-file \"eemacs-pv\" t))) (with-temp-buffer (insert-file-contents \"" EEMACS_PREVIEW_TEST "\")"
                                       " (let (r form (lexical-binding t)) (while (setq form (ignore-error end-of-file (read (current-buffer)))) (setq r (eval form t))) (princ r))))");
        if (bad != "\"\"") std::printf("%s\n", bad.c_str());
        CHECK(bad == "\"\"");
    }
    {
        std::printf("engine: four hundred languages: what a file is, where its lines go, who formats and checks it\n");
        const std::string bad = e.eval("(progn (setq rig-root (file-name-as-directory (make-temp-file \"eemacs-la\" t))) (with-temp-buffer (insert-file-contents \"" EEMACS_LANGUAGES_TEST "\")"
                                       " (let (r form (lexical-binding t)) (while (setq form (ignore-error end-of-file (read (current-buffer)))) (setq r (eval form t))) (princ r))))");
        if (bad != "\"\"") std::printf("%s\n", bad.c_str());
        CHECK(bad == "\"\"");
    }
    {
        std::printf("engine: nothing typed is lost in a crash; git without its words; shortcuts of one's own; a file renamed with its imports\n");
        const std::string bad = e.eval("(progn (setq rig-root (file-name-as-directory (make-temp-file \"eemacs-nc\" t)) rig-server \"" EEMACS_MOVE_SERVER "\") (let ((eemacs-auto-eglot nil)) (with-temp-buffer (insert-file-contents \"" EEMACS_NEWCOMER_TEST "\")"
                                       " (let (r form (lexical-binding t)) (while (setq form (ignore-error end-of-file (read (current-buffer)))) (setq r (eval form t))) (princ r)))))");
        if (bad != "\"\"") std::printf("%s\n", bad.c_str());
        CHECK(bad == "\"\"");
    }
    {
        std::printf("engine: kill-emacs ends the engine, not the process\n");
        (void)e.eval("(kill-emacs)");
        CHECK(!e.snapshot()->alive);
    }
    std::filesystem::remove_all(dir);
}
