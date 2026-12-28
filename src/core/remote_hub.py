# eemacs's terminals on a server.
#
# One of these runs for a user, started by the helper (remote_helper.py) when
# the first terminal opens. It holds the shells, so a connection that drops
# takes nothing with it: the editor comes back, says how much of a terminal's
# output it has, and gets the rest. It ends a minute after the last terminal.
#
# The editor speaks to it through a socket ssh carries (src/gui/app/editor/
# far_shell.cpp is the other end). A message is a letter, a u32 length, and that
# many bytes; fields inside one are a u32 length and bytes each.
#   from the editor     A attach [token, offset, cols, rows, folder, project, program, new]
#                       i typed    w [cols, rows]    P (here)    k close it    q leaving
#                       d [id] a file opened for `eemacs --wait` is done with
#   to the editor       S [offset, replay ends, input had, cols, rows, what sets it up]
#                       o output    x the program ended    n there is no such terminal
#                       p [input had]    e [id, wait, folder, file...] open these
#   from the helper     V [NAME=VALUE...]   l (lists them)
#   from `eemacs FILE`  E [token, wait, folder, file...] -> D [code, why]
import errno, fcntl, os, pty, re, select, signal, socket, stat, struct, sys, termios, time

HERE = sys.argv[1]
MOST, KEPT = 4 << 20, 3 << 20   # a terminal's output kept for an editor that is away
AHEAD = 1 << 20                 # ... and how far a program may run ahead of one that is here
DAY = 86400

terms, clients, dying = {}, [], []
env = dict(os.environb)
edits = [0]


def message(kind, body=b''):
    return kind + struct.pack('>I', len(body)) + body


def pack(*fields):
    out = []
    for f in fields:
        f = f if isinstance(f, bytes) else os.fsencode(str(f))
        out += [struct.pack('>I', len(f)), f]
    return b''.join(out)


def unpack(body):
    out, at = [], 0
    while at + 4 <= len(body):
        n = struct.unpack_from('>I', body, at)[0]
        out.append(bytes(body[at + 4:at + 4 + n]))
        at += 4 + n
    return out


class State(object):
    """What output that is no longer kept had set, said again before what is."""
    SEQ = re.compile(rb'\x1b(?:\[\?([\d;]+)([hl])|\[([<>=])([\d;]*)u|\[>4;?(\d*)m|\]([012]);([^\x07\x1b]{0,512})(?:\x07|\x1b\\)|(c))')

    def __init__(self):
        self.modes, self.keys, self.other, self.title = {}, [], b'', b''

    def saw(self, data):
        for m in self.SEQ.finditer(data):
            if m.group(1):
                for n in m.group(1).split(b';'):
                    self.modes.pop(n, None)
                    self.modes[n] = m.group(2)
            elif m.group(3) == b'<':
                del self.keys[-int(m.group(4) or 1):]
            elif m.group(3) == b'>':
                self.keys = self.keys[-15:] + [m.group(4)]
            elif m.group(5) is not None:
                self.other = m.group(5)
            elif m.group(6):
                self.title = m.group(7)
            elif m.group(8):
                self.__init__()

    def say(self):
        out = b''
        for n, how in self.modes.items():
            if how == b'h' or n not in (b'47', b'1047', b'1049'):
                out += b'\x1b[?' + n + how
        out += b''.join(b'\x1b[>' + k + b'u' for k in self.keys)
        if self.other:
            out += b'\x1b[>4;' + self.other + b'm'
        return out + (b'\x1b]2;' + self.title + b'\x07' if self.title else b'')


class Term(object):
    def __init__(self, token, cols, rows, folder, project, program):
        self.token, self.project, self.cols, self.rows = token, project, cols, rows
        self.ring, self.base, self.before = bytearray(), 0, State()
        self.out, self.had, self.client = bytearray(), 0, None
        self.born = self.left = time.time()
        self.ended = False
        self.grow = 0   # (when it gets back the row that was taken for it to draw itself again)
        e = dict(env)
        for k in (b'COLUMNS', b'LINES', b'SHLVL', b'PWD', b'OLDPWD', b'_', b'TMUX', b'STY'):
            e.pop(k, None)
        e.update({b'EEMACS_TERM': token, b'TERM': b'xterm-256color', b'COLORTERM': b'truecolor', b'TERM_PROGRAM': b'eemacs'})
        # `eemacs FILE` opens it in the window this terminal is in; and so does a program that wants an editor, if nothing says which
        e[b'PATH'] = os.fsencode(HERE) + b'/bin:' + (e.get(b'PATH') or b'/usr/local/bin:/usr/bin:/bin')
        if not e.get(b'EDITOR') and not e.get(b'VISUAL'):
            e[b'EDITOR'] = b'eemacs --wait'
        sh = program or e.get(b'SHELL') or b'/bin/sh'
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            try:
                for s in (signal.SIGHUP, signal.SIGINT, signal.SIGPIPE, signal.SIGTERM, signal.SIGXFSZ):
                    signal.signal(s, signal.SIG_DFL)
                fcntl.ioctl(0, termios.TIOCSWINSZ, struct.pack('HHHH', rows, cols, 0, 0))
                for d in (folder, os.path.expanduser(b'~'), b'/'):
                    try:
                        os.chdir(d)
                        break
                    except OSError:
                        pass
                e[b'PWD'] = os.getcwdb()
                name = os.path.basename(sh)
                # (what a login shell sets up is in the surroundings already; a Mac's terminal runs a login shell)
                os.execvpe(sh, [b'-' + name if sys.platform == 'darwin' else name], e)
            except BaseException as x:
                os.write(2, os.fsencode('%s: %s\r\n' % (os.fsdecode(sh), x)))
            os._exit(127)
        os.set_inheritable(self.fd, False)
        fcntl.fcntl(self.fd, fcntl.F_SETFL, fcntl.fcntl(self.fd, fcntl.F_GETFL) | os.O_NONBLOCK)

    def end(self):
        return self.base + len(self.ring)

    def read(self):
        got = 0
        while got < 1 << 20:
            try:
                data = os.read(self.fd, 65536)
            except OSError as e:
                if e.errno in (errno.EAGAIN, errno.EINTR):
                    break
                data = b''
            if not data:
                self.over()
                break
            self.ring += data
            got += len(data)
        if len(self.ring) > MOST:
            cut = len(self.ring) - KEPT
            line = self.ring.find(b'\n', cut, cut + 65536)   # (not in the middle of a sequence)
            cut = line + 1 if line >= 0 else cut
            self.before.saw(bytes(self.ring[:cut]))
            del self.ring[:cut]
            self.base += cut

    def write(self):
        try:
            n = os.write(self.fd, self.out[:65536])
            del self.out[:n]
        except OSError as e:
            if e.errno not in (errno.EAGAIN, errno.EINTR):
                self.out.clear()

    def size(self, cols, rows):
        self.grow = 0
        if self.ended or (cols, rows) == (self.cols, self.rows):
            return
        self.cols, self.rows = cols, rows
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack('HHHH', rows, cols, 0, 0))

    def front(self):
        """The group of the program in front, or 0: the shell is."""
        try:
            g = os.tcgetpgrp(self.fd) if not self.ended else 0
        except OSError:
            g = 0
        return 0 if g in (self.pid, -1) else g

    def over(self):
        if self.ended:
            return
        self.ended = True
        os.close(self.fd)
        self.fd = -1
        try:
            os.kill(self.pid, signal.SIGHUP)
        except OSError:
            pass
        dying.append((self.pid, time.time() + 0.5))

    def close(self):
        self.over()
        terms.pop(self.token, None)


class Client(object):
    def __init__(self, sock):
        sock.setblocking(False)
        self.sock, self.inp, self.out = sock, bytearray(), bytearray()
        self.term, self.at, self.told_end = None, 0, False
        self.heard = self.pinged = time.time()
        self.edit = None   # (an `eemacs --wait` that waits: its number)
        self.asked = None  # ... from which terminal, and for what
        self.closing = False

    def say(self, kind, *fields):
        self.out += message(kind, pack(*fields))

    def behind(self):
        return len(self.out) + (self.term.end() - self.at if self.term else 0)

    def attach(self, f):
        token, offset, cols, rows, folder, project, program, new = f[:8]
        cols, rows = int(cols), int(rows)
        t = terms.get(token)
        if not cols:   # (it isn't shown yet: the size stays what it was)
            cols, rows = (t.cols, t.rows) if t else (80, 24)
        cols, rows = max(2, cols), max(1, rows)
        if t is None:
            if new != b'1':
                self.out += message(b'n')
                self.closing = True
                return
            t = terms[token] = Term(token, cols, rows, folder, project, program)
        if t.client:
            t.client.term = None
            t.client.drop()
        t.client, self.term = self, t
        if offset and t.base <= int(offset) <= t.end():
            self.at = int(offset)
            self.say(b'S', self.at, self.at, t.had, t.cols, t.rows, b'')
            t.size(cols, rows)
        else:
            self.start_over()
            if t.end():   # (a program that has the whole screen draws it again when its size changes)
                now = State()
                now.saw(t.before.say() + bytes(t.ring))
                if any(now.modes.get(m) == b'h' for m in (b'47', b'1047', b'1049')) and (cols, rows) == (t.cols, t.rows) and rows > 1:
                    t.size(cols, rows - 1)
                    t.grow = time.time() + 0.06
                    return self.waited(token)
            t.size(cols, rows)
        self.waited(token)

    def waited(self, token):
        for c in clients:   # (what is still waited for: the editor may be another one now)
            if c.edit and c.asked[0] == token:
                self.say(b'e', c.edit, *c.asked[1:])

    def start_over(self):
        t = self.term
        self.at = t.base
        self.say(b'S', t.base, t.end(), t.had, t.cols, t.rows, t.before.say())

    def feed(self):
        t = self.term
        if not t:
            return
        if self.at < t.base:
            self.start_over()
        while len(self.out) < 1 << 18 and self.at < t.end():
            piece = bytes(t.ring[self.at - t.base:self.at - t.base + 65536])
            self.out += message(b'o', piece)
            self.at += len(piece)
        if t.ended and self.at == t.end() and not self.told_end:
            self.told_end = self.closing = True
            self.out += message(b'x')
            terms.pop(t.token, None)

    def read(self):
        try:
            data = self.sock.recv(1 << 18)
        except (BlockingIOError, InterruptedError):
            return
        except OSError:
            data = b''
        if not data:
            return self.drop()
        self.heard = time.time()
        self.inp += data
        at = 0
        while len(self.inp) - at >= 5:
            n = struct.unpack_from('>I', self.inp, at + 1)[0]
            if len(self.inp) - at - 5 < n:
                break
            kind, body = bytes(self.inp[at:at + 1]), bytes(self.inp[at + 5:at + 5 + n])
            at += 5 + n
            self.told(kind, body)
        del self.inp[:at]

    def told(self, kind, body):
        t = self.term
        if kind == b'i' and t:
            t.had += len(body)
            if not t.ended:
                t.out += body
                t.write()
        elif kind == b'w' and t:
            cols, rows = [int(v) for v in unpack(body)]
            t.size(max(2, cols), max(1, rows))
        elif kind == b'A':
            self.attach(unpack(body))
        elif kind in (b'k', b'q') and t:
            if kind == b'k' or not t.front():
                t.close()
            self.closing = True
        elif kind == b'd':
            for c in clients:
                if c.edit == body:
                    c.done(0)
        elif kind == b'V':
            env.clear()
            env.update(kv.split(b'=', 1) for kv in unpack(body) if b'=' in kv)
            self.out += message(b'V')
        elif kind == b'l':
            out = []
            for x in terms.values():
                out += [x.token, x.pid, x.front(), '1' if x.client else '0', x.project, '1' if x.ended else '0', int(x.born)]
            self.out += message(b'l', pack(*out))
            self.closing = True
        elif kind == b'E':
            f = unpack(body)
            t = terms.get(f[0])
            if not t or not t.client:
                return self.done(1, 'the window of this terminal is away' if t else 'this works in a terminal of eemacs')
            edits[0] += 1
            self.edit = b'%d.%d' % (os.getpid(), edits[0])
            self.asked = f
            t.client.say(b'e', self.edit, *f[1:])
            if f[1] != b'1':
                self.done(0)

    def done(self, code, why=''):
        self.say(b'D', code, why)
        self.edit, self.closing = None, True

    def write(self):
        try:
            n = self.sock.send(self.out[:1 << 18])
            del self.out[:n]
        except (BlockingIOError, InterruptedError):
            return
        except OSError:
            self.drop()

    def drop(self):
        if self.term and self.term.client is self:
            self.term.client, self.term.left = None, time.time()
        self.term = None
        if self in clients:
            clients.remove(self)
            self.sock.close()


def ready(reads, writes, wait):
    if sys.platform == 'darwin' or not hasattr(select, 'poll'):   # (poll there doesn't know terminals)
        r, w, _ = select.select(reads, writes, [], wait)
        return set(r), set(w)
    p, both = select.poll(), {}
    for fd in reads:
        both[fd] = select.POLLIN
    for fd in writes:
        both[fd] = both.get(fd, 0) | select.POLLOUT
    for fd, what in both.items():
        p.register(fd, what)
    r, w = set(), set()
    for fd, what in p.poll(wait * 1000):
        if what & ~select.POLLOUT and both[fd] & select.POLLIN:
            r.add(fd)
        if what & ~select.POLLIN and both[fd] & select.POLLOUT:
            w.add(fd)
    return r, w


CLI = r'''
import os, socket, struct, sys
def pack(*f): return b"".join(struct.pack(">I", len(x)) + x for x in f)
wait, files, line = b"0", [], b""
for a in sys.argv[1:]:
    b = os.fsencode(a)
    if a in ("-w", "--wait"): wait = b"1"
    elif a in ("-h", "--help"): sys.exit(print("usage: eemacs [--wait] FILE[:LINE[:COLUMN]]... | FOLDER\n\nOpens it in the window this terminal is in. --wait: until its tab is closed.") or 0)
    elif a[:1] == "+" and a[1:].replace(":", "").isdigit(): line = b[1:]
    elif a[:1] == "-" and len(a) > 1 and not os.path.lexists(a): sys.exit("eemacs: no option is called " + a)
    else:
        at = line
        if not os.path.lexists(b):
            name, sep, n = b.rpartition(b":")
            if name and n.isdigit():
                more, sep, m = name.rpartition(b":")
                if more and m.isdigit() and not os.path.lexists(name): name, n = more, m + b":" + n
                b, at = name, n
        files += [os.path.abspath(b), at]
        line = b""
if not files: files = [os.getcwdb(), b""]
s = socket.socket(socket.AF_UNIX)
try: s.connect(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "hub-1"))
except OSError: sys.exit("eemacs: this works in a terminal of eemacs")
body = pack(os.environb.get(b"EEMACS_TERM", b""), wait, os.getcwdb(), *files)
s.sendall(b"E" + struct.pack(">I", len(body)) + body)
got = b""
try:
    while len(got) < 5 or len(got) < 5 + struct.unpack(">I", got[1:5])[0]:
        d = s.recv(4096)
        if not d: sys.exit("eemacs: the terminals ended")
        got += d
except KeyboardInterrupt: sys.exit(130)
n = struct.unpack(">I", got[5:9])[0]
why = got[13 + n:].decode("utf-8", "replace")
if why: sys.stderr.write("eemacs: " + why + "\n")
sys.exit(int(got[9:9 + n]))
'''


def main():
    signal.signal(signal.SIGHUP, signal.SIG_IGN)
    mask = os.umask(0o077)
    os.makedirs(os.path.join(HERE, 'bin'), 0o700, exist_ok=True)
    cli, new = os.path.join(HERE, 'bin/eemacs'), os.path.join(HERE, 'bin/.new%d' % os.getpid())
    with open(new, 'w') as f:
        f.write('#!%s\n%s' % (sys.executable or '/usr/bin/env python3', CLI))
    os.chmod(new, 0o700)
    os.rename(new, cli)
    at = os.path.join(HERE, 'hub-1')
    listener = socket.socket(socket.AF_UNIX)
    # one of them: whoever holds the lock (it goes with its holder, however that ends)
    lock = os.open(at + '.lock', os.O_RDWR | os.O_CREAT, 0o600)
    try:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError:
        os.write(1, b'taken\n')
        return
    if os.path.lexists(at):
        os.unlink(at)
    listener.bind(at)
    listener.listen(32)
    listener.setblocking(False)
    os.write(1, b'ok\n')
    null = os.open(os.devnull, os.O_RDWR)
    for fd in (0, 1, 2):
        os.dup2(null, fd)
    os.umask(mask)
    used = beat = fresh = time.time()
    while True:
        for c in list(clients):
            c.feed()
            if c.closing and not c.out:
                c.drop()
        reads, writes = [listener.fileno()], []
        by = {}
        for c in clients:
            by[c.sock.fileno()] = c
            if not c.term or len(c.term.out) < 1 << 20:
                reads.append(c.sock.fileno())
            if c.out:
                writes.append(c.sock.fileno())
        for t in terms.values():
            if t.ended:
                continue
            by[t.fd] = t
            if not t.client or t.client.behind() < AHEAD:
                reads.append(t.fd)
            if t.out:
                writes.append(t.fd)
        r, w = ready(reads, writes, 0.06 if dying or any(t.grow for t in terms.values()) else 5)
        for t in list(terms.values()):
            if t.grow and time.time() >= t.grow:
                t.size(t.cols, t.rows + 1)
        for fd in w:
            x = by[fd]
            if not (isinstance(x, Client) and x not in clients) and not (isinstance(x, Term) and x.ended):
                x.write()
        for fd in r:
            if fd == listener.fileno():
                try:
                    clients.append(Client(listener.accept()[0]))
                except OSError:
                    pass
                continue
            x = by[fd]
            if not (isinstance(x, Client) and x not in clients) and not (isinstance(x, Term) and x.ended):
                x.read()
        now = time.time()
        for pid, when in list(dying):
            try:
                gone = os.waitpid(pid, os.WNOHANG)[0] != 0
                if not gone and now > when:
                    os.kill(pid, signal.SIGKILL)
            except OSError:
                gone = True
            if gone:
                dying.remove((pid, when))
        if terms or clients:
            used = now
        elif now - used > 60 and not dying:
            break
        if now - beat < 5:
            continue
        beat = now
        if now - fresh > 3600:   # (what clears /tmp of old files leaves these alone)
            fresh = now
            for f in (HERE, at, at + '.lock', os.path.join(HERE, 'bin'), cli):
                try:
                    os.utime(f)
                except OSError:
                    pass
        for c in list(clients):   # an editor that went without a word (a laptop closed) must not hold a program up
            if c.term and now - c.pinged > 10:
                c.pinged = now
                c.say(b'p', c.term.had)
            if c.term and now - c.heard > 35:
                c.drop()
        for t in list(terms.values()):
            if not t.client and now - t.left > DAY and not t.front():
                t.close()
    os.unlink(at)


main()
