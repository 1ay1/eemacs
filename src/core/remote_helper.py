# eemacs's hands on a server.
#
# Sent over the ssh connection and run from memory: nothing is installed, and
# it ends with the connection. It answers questions about files, runs programs,
# and says what changed in the folders it was asked about, so the editor can
# keep what it knows and still never show something stale (src/core/remote.cpp
# is the other end).
#
# A message is a u32 length and then its fields, each a u32 length and bytes:
#   asked     [id, what, arguments...]
#   answered  [id, "ok", ...] or [id, "err", errno, what the system said]
#   told      ["0", what, ...]
# What changed is always told before the answer to whatever changed it.
import ctypes, errno, os, select, shutil, signal, socket, stat, struct, subprocess, sys, tempfile, threading, time

FROM = sys.stdin.buffer
TO = os.dup(1)
os.dup2(os.open(os.devnull, os.O_WRONLY), 1)   # (a stray print must not break the stream)
OUT = threading.RLock()
BIG = 4000        # a folder with more names than this is asked about a name at a time
PIECE = 1 << 20


def enc(v):
    return v if isinstance(v, bytes) else os.fsencode(v if isinstance(v, str) else str(v))


def send(fields):
    parts = []
    for f in fields:
        f = enc(f)
        parts.append(struct.pack('>I', len(f)))
        parts.append(f)
    body = b''.join(parts)
    data = memoryview(struct.pack('>I', len(body)) + body)
    with OUT:
        while data:
            data = data[os.write(TO, data):]


# ── what a file is ───────────────────────────────────────────────────────

names = {}


def name_of(kind, n):
    k = (kind, n)
    if k not in names:
        try:
            if kind == 'u':
                import pwd
                names[k] = pwd.getpwuid(n).pw_name
            else:
                import grp
                names[k] = grp.getgrgid(n).gr_name
        except Exception:
            names[k] = str(n)
    return names[k]


def record(path, st=None):
    """What a file is, tab-separated: its link's target last. Empty: no such file."""
    try:
        if st is None:
            st = os.lstat(path)
    except OSError:
        return b''
    mode, target = st.st_mode, b''
    if stat.S_ISLNK(st.st_mode):
        try:
            target = os.readlink(path)
        except OSError:
            pass
        try:
            mode = os.stat(path).st_mode
        except OSError:
            mode = 0
    return b'\t'.join([enc(v) for v in (st.st_mode, mode, st.st_nlink, st.st_uid, st.st_gid, st.st_size, st.st_mtime_ns,
                                         st.st_ctime_ns, st.st_atime_ns, st.st_ino, st.st_dev, name_of('u', st.st_uid),
                                         name_of('g', st.st_gid), target)])


# ── what changes ─────────────────────────────────────────────────────────

IN_MODIFY, IN_ATTRIB, IN_CLOSE_WRITE = 0x2, 0x4, 0x8
IN_MOVED, IN_CREATE, IN_DELETE, IN_DELETE_SELF, IN_MOVE_SELF = 0xC0, 0x100, 0x200, 0x400, 0x800
IN_UNMOUNT, IN_Q_OVERFLOW, IN_IGNORED, IN_ONLYDIR = 0x2000, 0x4000, 0x8000, 0x1000000
MASK = IN_MODIFY | IN_ATTRIB | IN_CLOSE_WRITE | IN_MOVED | IN_CREATE | IN_DELETE | IN_DELETE_SELF | IN_MOVE_SELF | IN_ONLYDIR


class Watch(object):
    """Folders the system tells us about (Linux). Elsewhere, and on a network
    disk, nothing does: `add` says no and the editor asks again instead."""

    def __init__(self):
        self.fd, self.paths, self.wds, self.lock = -1, {}, {}, threading.RLock()
        self.slow, self.looks = {}, False   # folders nothing tells about, and when each last changed: looked at now and then
        try:
            self.libc = ctypes.CDLL(None, use_errno=True)
            if not os.environ.get('EEMACS_NO_INOTIFY'):
                self.fd = self.libc.inotify_init1(os.O_NONBLOCK | os.O_CLOEXEC)
        except Exception:
            self.fd = -1
        self.far = []
        try:
            with open('/proc/self/mountinfo', 'rb') as f:
                for line in f:
                    at, kind = line.split(b' ')[4], line.split(b' - ')[1].split(b' ')[0]
                    if kind.startswith((b'nfs', b'cifs', b'smb', b'fuse', b'9p', b'ceph', b'afs', b'virtiofs', b'drvfs')):
                        self.far.append(at)
        except Exception:
            pass

    def add(self, path):
        if self.fd < 0:
            return False
        real = os.path.realpath(path)
        for at in self.far:
            if real == at or real.startswith(at.rstrip(b'/') + b'/'):
                return False
        with self.lock:
            if path in self.wds:
                return True
            wd = self.libc.inotify_add_watch(self.fd, path, MASK)
            if wd < 0:
                return False
            self.wds[path] = wd
            self.paths.setdefault(wd, set()).add(path)
            return True

    def look(self, path):
        """A project's folder the system can't tell us about: what comes and goes in it is seen all the same."""
        try:
            when = os.stat(path).st_mtime_ns
        except OSError:
            return
        with self.lock:
            first = not self.looks
            self.looks = True
            if len(self.slow) < 2000:
                self.slow.setdefault(path, when)
        if first:
            t = threading.Thread(target=self.looking)
            t.daemon = True
            t.start()

    def looking(self):
        while True:
            began = time.time()
            for path, was in list(self.slow.items()):
                try:
                    now = os.stat(path).st_mtime_ns
                except OSError:
                    now = 0
                if now != was:
                    self.slow[path] = now
                    send(['0', 'forget', path])
                if not now:
                    self.slow.pop(path, None)
            time.sleep(max(2, 20 * (time.time() - began)))   # (a slow disk is asked less often)

    def drop(self, wd):
        for p in self.paths.pop(wd, ()):
            self.wds.pop(p, None)

    def tell(self):
        """Read what happened and tell the editor, all under one lock: when this
        returns, everything that had happened has been told."""
        if self.fd < 0:
            return
        with OUT, self.lock:
            seen, order = {}, []
            while True:
                try:
                    buf = os.read(self.fd, 65536)
                except OSError:
                    break
                at = 0
                while at + 16 <= len(buf):
                    wd, mask, _, n = struct.unpack_from('iIII', buf, at)
                    name = buf[at + 16:at + 16 + n].rstrip(b'\0')
                    at += 16 + n
                    if mask & IN_Q_OVERFLOW:
                        send(['0', 'forget', ''])
                        return
                    if mask & (IN_IGNORED | IN_UNMOUNT | IN_DELETE_SELF | IN_MOVE_SELF):
                        for p in self.paths.get(wd, ()):
                            send(['0', 'forget', p])
                        if mask & IN_MOVE_SELF:
                            self.libc.inotify_rm_watch(self.fd, wd)
                        self.drop(wd)
                        continue
                    if not name:
                        continue
                    if (wd, name) not in seen:
                        order.append((wd, name))
                    seen[(wd, name)] = seen.get((wd, name), 0) | mask
            by = {}
            for wd, name in order:
                by.setdefault(wd, []).append(name)
            for wd, changed in by.items():
                for p in list(self.paths.get(wd, ())):
                    out, real = ['0', 'changed', p], False
                    for name in changed:
                        out += [name, record(os.path.join(p, name))]
                        # (made, gone or written to the end: more than a log growing)
                        real = real or bool(seen[(wd, name)] & (IN_CREATE | IN_DELETE | IN_MOVED | IN_CLOSE_WRITE))
                    out.insert(3, '1' if real else '0')
                    out.insert(4, record(p))
                    send(out)

    def run(self):
        p = select.poll()
        p.register(self.fd, select.POLLIN)
        while True:
            try:
                p.poll()
            except OSError:
                return
            time.sleep(0.02)   # (a build writes a thousand files: told together)
            self.tell()


watch = Watch()

# ── a program's surroundings ─────────────────────────────────────────────

# What a login shell sets up (nvm, cargo, pyenv, a PATH of your own): a program
# run from here must find what it would find in a terminal there.
shell_env, env_ready = dict(os.environb), threading.Event()


def read_env():
    try:
        sh = os.environ.get('SHELL') or '/bin/sh'
        base = os.path.basename(sh)
        mark = b'\1eemacs\1'
        say = "printf '\\001eemacs\\001'; env -0; printf '\\001eemacs\\001'"
        flags = ['-lic'] if base in ('bash', 'zsh') else ['-lc'] if base in ('sh', 'dash', 'ash', 'ksh', 'fish', 'mksh') else ['-c']
        p = subprocess.Popen([sh] + flags + [say], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                             start_new_session=True)
        try:
            out = p.communicate(timeout=8)[0]
        except subprocess.TimeoutExpired:
            os.killpg(p.pid, signal.SIGKILL)
            out = b''
        parts = out.split(mark)
        if len(parts) >= 3:
            got = dict(kv.split(b'=', 1) for kv in parts[1].split(b'\0') if b'=' in kv)
            if got.get(b'PATH'):
                for k in (b'SHLVL', b'PWD', b'OLDPWD', b'_', b'TERM'):
                    got.pop(k, None)
                shell_env.clear()
                shell_env.update(got)
    except Exception:
        pass
    # language servers eemacs was let fetch for this computer (eemacs-servers.el), after its own
    ours = os.path.join(os.path.expanduser(b'~'), b'.local/share/eemacs/servers')
    shell_env[b'PATH'] = b':'.join([shell_env.get(b'PATH') or b'/usr/local/bin:/usr/bin:/bin', ours + b'/node_modules/.bin', ours + b'/bin'])
    env_ready.set()
    # told once, so that nobody has to ask where a program is, or whether there is one
    found = {}
    for d in shell_env[b'PATH'].split(b':'):
        try:
            for n in os.listdir(d):
                if n not in found and os.access(os.path.join(d, n), os.X_OK):
                    found[n] = d
        except OSError:
            pass
    out = ['0', 'env', b'\0'.join(k + b'=' + v for k, v in shell_env.items())]
    for n, d in found.items():
        out += [n, d]
    send(out)


def which(name, path=None):
    env_ready.wait(9)
    return enc(shutil.which(os.fsdecode(name), path=os.fsdecode(path or shell_env.get(b'PATH', b'/usr/bin:/bin'))) or '')


running = {}


def run(rid, a):
    cwd, stdin, n = a[0], a[1], int(a[2])
    env_ready.wait(9)
    env = dict(shell_env)
    for kv in a[3:3 + n]:
        if b'=' in kv:
            k, v = kv.split(b'=', 1)
            env[k] = v
        else:
            env.pop(kv, None)
    argv = a[3 + n:]
    if b'/' not in argv[0]:
        found = which(argv[0], env.get(b'PATH'))
        if not found:
            raise OSError(errno.ENOENT, 'no program is called ' + os.fsdecode(argv[0]))
        argv[0] = found
    p = subprocess.Popen(argv, cwd=cwd or None, env=env, stdin=subprocess.PIPE if stdin else subprocess.DEVNULL,
                         stdout=subprocess.PIPE, stderr=subprocess.PIPE, start_new_session=True)
    running[rid] = p
    try:
        out, err = p.communicate(stdin or None)
    finally:
        running.pop(rid, None)
    return [p.returncode, out, err]


# ── what can be asked ────────────────────────────────────────────────────

parts = {}   # a file on its way here, by its token


def do_dir(a):
    # Watched before it is read: what changes meanwhile is told after.
    path = a[0]
    watched = watch.add(path)
    out, n = [], 0
    with os.scandir(path) as it:
        for e in it:
            n += 1
            if n > BIG:
                return ['big']
            try:
                st = e.stat(follow_symlinks=False)
            except OSError:
                continue
            out += [e.name, record(e.path, st)]
    return ['1' if watched else '0', record(path)] + out


def do_read(a):
    path, at, most = a[0], int(a[1]), int(a[2])
    with open(path, 'rb') as f:
        st = os.fstat(f.fileno())
        if not stat.S_ISREG(st.st_mode) and at:
            return [record(path), b'']
        if most and len(a) > 3 and st.st_size > most:   # (asked ahead: only if it is small)
            return [record(path)]
        if at:
            f.seek(at)
        return [record(path), f.read(most) if most else f.read()]


def do_part(a):
    f = parts.get(a[0])
    if f is None:
        f = parts[a[0]] = tempfile.SpooledTemporaryFile(max_size=32 << 20)
    f.write(a[1])
    return []


def do_write(a):
    """The whole of it is here before the file is touched: a connection that
    drops halfway leaves the file as it was."""
    path, how, mode, token = a[0], a[1].decode(), a[2], a[3]
    if token:
        src = parts.pop(token)
        src.seek(0)
    flags = os.O_WRONLY | os.O_CREAT
    if how == 'append':
        flags |= os.O_APPEND
    elif how == 'new':
        flags |= os.O_EXCL
    elif not how.startswith('at '):
        flags |= os.O_TRUNC
    fd = os.open(path, flags, int(mode) if mode else 0o666)
    with os.fdopen(fd, 'wb') as f:
        if how.startswith('at '):
            f.seek(int(how[3:]))
        if token:
            shutil.copyfileobj(src, f, PIECE)
        else:
            f.write(a[4])
        f.flush()
        try:
            os.fsync(f.fileno())
        except OSError:
            pass
    return [record(path)]


def do_delete(a):
    path, how = a[0], a[1]
    if how == b'tree':
        shutil.rmtree(path)
    elif how == b'dir':
        os.rmdir(path)
    else:
        os.unlink(path)
    return []


def do_trash(a):
    """Out of sight and still there: the server's own trash."""
    path = a[0]
    home = os.environb.get(b'XDG_DATA_HOME') or os.path.join(os.path.expanduser(b'~'), b'.local/share')
    files, info = os.path.join(home, b'Trash/files'), os.path.join(home, b'Trash/info')
    os.makedirs(files, 0o700, exist_ok=True)
    os.makedirs(info, 0o700, exist_ok=True)
    base = os.path.basename(path.rstrip(b'/'))
    name, k = base, 2
    while os.path.lexists(os.path.join(files, name)) or os.path.lexists(os.path.join(info, name + b'.trashinfo')):
        name, k = base + b'.' + enc(k), k + 1
    from urllib.parse import quote
    with open(os.path.join(info, name + b'.trashinfo'), 'w') as f:
        f.write('[Trash Info]\nPath=%s\nDeletionDate=%s\n' % (quote(path), time.strftime('%Y-%m-%dT%H:%M:%S')))
    shutil.move(os.fsdecode(path), os.fsdecode(os.path.join(files, name)))
    return []


def do_rename(a):
    if a[2] != b'1' and os.path.lexists(a[1]):
        raise OSError(errno.EEXIST, 'File exists')
    try:
        os.rename(a[0], a[1])
    except OSError as e:
        if e.errno != errno.EXDEV:
            raise
        shutil.move(os.fsdecode(a[0]), os.fsdecode(a[1]))
    return []


def do_copy(a):
    src, dst, over, keep = a[0], a[1], a[2] == b'1', a[3] == b'1'
    if not over and os.path.lexists(dst):
        raise OSError(errno.EEXIST, 'File exists')
    if os.path.isdir(src):
        shutil.copytree(os.fsdecode(src), os.fsdecode(dst), symlinks=True)
    else:
        (shutil.copy2 if keep else shutil.copy)(os.fsdecode(src), os.fsdecode(dst))
    return []


def do_link(a):
    if a[2] == b'1' and os.path.lexists(a[1]):
        os.unlink(a[1])
    os.symlink(a[0], a[1]) if a[3] == b's' else os.link(a[0], a[1])
    return []


def do_mkdir(a):
    os.makedirs(a[0], exist_ok=True) if a[1] == b'1' else os.mkdir(a[0])
    return []


def do_chmod(a):
    os.chmod(a[0], int(a[1]))
    return [record(a[0])]


def do_utime(a):
    os.utime(a[0], ns=(int(a[1]), int(a[1])))
    return [record(a[0])]


def do_access(a):
    return ['1' if os.access(a[0], {b'r': os.R_OK, b'w': os.W_OK, b'x': os.X_OK}[a[1]]) else '0']


def do_space(a):
    v = os.statvfs(a[0])
    return [v.f_blocks * v.f_frsize, v.f_bfree * v.f_frsize, v.f_bavail * v.f_frsize]


def do_watch(a):
    for d in a:
        if not watch.add(d):
            watch.look(d)
    return []


class Ignored(object):
    """The top .gitignore's common shapes, as the panel reads them here (project_scan.cpp)."""

    def __init__(self, root):
        self.names, self.top, self.ends, self.starts = set(), set(), [], []
        try:
            with open(os.path.join(root, b'.gitignore'), 'rb') as f:
                lines = f.read().split(b'\n')
        except OSError:
            lines = []
        for l in lines:
            l = l.rstrip(b'\r ')
            if not l or l[:1] in (b'#', b'!'):
                continue
            l = l[:-1] if l.endswith(b'/') else l
            if not l:
                continue
            if l[:1] == b'/':
                self.top.add(l[1:])
            elif b'/' in l:
                continue
            elif l[:1] == b'*' and b'*' not in l[1:]:
                self.ends.append(l[1:])
            elif l[-1:] == b'*' and b'*' not in l[:-1]:
                self.starts.append(l[:-1])
            elif not any(c in l for c in (b'*', b'?', b'[')):
                self.names.add(l)
        self.ends, self.starts = tuple(self.ends), tuple(self.starts)

    def skip(self, name, depth):
        return (name in self.names or (depth == 0 and name in self.top) or bool(self.ends and name.endswith(self.ends)) or
                bool(self.starts and name.startswith(self.starts)))


def do_scan(a):
    """The project's tree: "DEPTH KIND NAME\\0" each, KIND d/f, or D/F where .gitignore names it."""
    root, limit, levels = a[0], int(a[1]), int(a[2])
    ignored, out, count, cut = Ignored(root), [], [0, 0], [False]

    def walk(d, depth, ign):
        kids = []
        try:
            with os.scandir(d) as it:
                for e in it:
                    if e.name == b'.git' or e.name.startswith(b'.#'):
                        continue
                    kids.append((not e.is_dir(follow_symlinks=False), e.name.lower(), e.name))
        except OSError:
            return
        kids.sort()
        for f, _, name in kids:
            i = ign or ignored.skip(name, depth)
            if i:
                count[1] = 0 if not ign else count[1]
                count[1] += 1
                if count[1] > 2000:
                    cut[0] = True
                    return
            else:
                count[0] += 1
                if count[0] > limit:
                    cut[0] = True
                    return
            kind = b'f' if f else b'd'
            out.append(b'%d %s %s' % (depth, kind.upper() if i else kind, name))
            if not f and depth + 1 < levels:
                walk(os.path.join(d, name), depth + 1, i)

    sys.setrecursionlimit(20000)
    walk(root, 0, False)
    return ['1' if cut[0] else '0', b'\0'.join(out)]


def procs():
    for p in os.listdir('/proc'):
        if p.isdigit():
            yield p


PROC = os.path.exists('/proc/self/stat') and not os.environ.get('EEMACS_NO_PROC')


def said(*argv):
    """What a small program of the system prints (ps, lsof: where there is no /proc)."""
    try:
        return subprocess.run(argv, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=5).stdout
    except (OSError, subprocess.TimeoutExpired):
        return b''


def cwd_of(pid):
    try:
        if PROC:
            return os.readlink(b'/proc/%d/cwd' % pid)
    except OSError:
        return b''
    for l in said('lsof', '-a', '-p', str(pid), '-d', 'cwd', '-Fn').split(b'\n'):
        if l[:1] == b'n':
            return l[1:]
    return b''


def line_of(pid):
    try:
        if PROC:
            with open('/proc/%d/cmdline' % pid, 'rb') as f:
                return f.read()
    except OSError:
        return b''
    return b'\0'.join(said('ps', '-o', 'args=', '-p', str(pid)).split()[:8])


# ── terminals that outlive the connection (remote_hub.py) ────────────────

def hub_place():
    """Where the hub's socket is: a folder only this user can look into."""
    at = os.environ.get('EEMACS_HUB') or '/tmp/eemacs-%d' % os.getuid()
    try:
        if os.statvfs(os.path.dirname(at)).f_flag & getattr(os, 'ST_NOEXEC', 8):   # (it has a command in it)
            raise OSError
        try:
            os.mkdir(at, 0o700)
        except FileExistsError:
            pass
        st = os.lstat(at)
        if not stat.S_ISDIR(st.st_mode) or st.st_uid != os.getuid() or st.st_mode & 0o077:
            raise OSError
    except OSError:
        at = os.path.expanduser('~/.local/share/eemacs/run')
        os.makedirs(at, 0o700, exist_ok=True)
    return at


def hub_ask(kind, body=b''):
    """One question to the hub, and its answer's fields; an error when there is no hub."""
    s = socket.socket(socket.AF_UNIX)
    s.settimeout(5)
    try:
        s.connect(os.path.join(hub_place(), 'hub-1'))
        s.sendall(kind + struct.pack('>I', len(body)) + body)
        got = b''
        while len(got) < 5 or len(got) < 5 + struct.unpack('>I', got[1:5])[0]:
            d = s.recv(65536)
            if not d:
                raise OSError(errno.EPIPE, 'the terminals ended')
            got += d
    finally:
        s.close()
    out, at = [], 5
    while at < len(got):
        n = struct.unpack_from('>I', got, at)[0]
        out.append(got[at + 4:at + 4 + n])
        at += 4 + n
    return out


hub_lock = threading.Lock()


def do_hub(a):
    """The hub's socket: it runs, and starts its shells in what a login shell sets up here now."""
    env_ready.wait(9)
    at, e = hub_place(), dict(shell_env)
    if e.get(b'SSH_AUTH_SOCK'):   # the keys lent to this connection: by a name that stays the same
        link = os.fsencode(at) + b'/agent'
        try:
            os.symlink(e[b'SSH_AUTH_SOCK'], link + b'.new')
            os.rename(link + b'.new', link)
            e[b'SSH_AUTH_SOCK'] = link
        except OSError:
            pass
    said_env = b''.join(struct.pack('>I', len(k) + len(v) + 1) + k + b'=' + v for k, v in e.items())
    with hub_lock:
        for left in (2, 1, 0):
            try:
                hub_ask(b'V', said_env)
                return [os.path.join(at, 'hub-1')]
            except OSError:
                if not left:
                    raise
            p = subprocess.Popen([sys.executable, '-c', 'import sys; exec(compile(sys.stdin.buffer.read(), "eemacs-hub", "exec"))', at],
                                 stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, start_new_session=True, cwd='/')
            p.stdin.write(a[0])
            p.stdin.close()
            if p.stdout.readline() != b'ok\n':   # (another is starting, or ending)
                time.sleep(0.2)


def hub_terms():
    try:
        f = hub_ask(b'l')
    except OSError:
        return []
    return [f[i:i + 7] for i in range(0, len(f), 7)]


def do_terms(a):
    """The terminals nobody has open: TOKEN, project, its folder, what runs in it ("": the shell), when it began."""
    out = []
    for token, pid, front, here, project, ended, born in hub_terms():
        if here != b'1' and ended != b'1':
            out += [token, project, cwd_of(int(front) or int(pid)), line_of(int(front)) if int(front) else b'', born]
    return out


terminals = {}


def do_term(a):
    """The terminal whose shell was started with EEMACS_TERM=TOKEN: where the
    program in front is, its command line, and which it is (nothing: the shell)."""
    time.sleep(0.2)   # (asked again and again while it prints: four times a second is enough)
    if not PROC:
        for token, pid, front, here, project, ended, born in hub_terms():
            if token == a[0]:
                front = int(front)
                return [cwd_of(front or int(pid)), line_of(front or int(pid)), front or '']
        return ['', '', '']
    pid = terminals.get(a[0])
    if pid is None:
        want = b'EEMACS_TERM=' + a[0]
        for p in sorted(procs(), key=int):
            try:
                with open('/proc/%s/environ' % p, 'rb') as f:
                    if want in f.read().split(b'\0'):
                        pid = p
                        break
            except OSError:
                continue
        if pid is None:
            return ['', '', '']
        terminals[a[0]] = pid
    with open('/proc/%s/stat' % pid, 'rb') as f:
        rest = f.read().rsplit(b')', 1)[1].split()   # state, parent, group, session, terminal, the group in front
    own, front = rest[2].decode(), rest[5].decode()
    with open('/proc/%s/cmdline' % front, 'rb') as f:
        line = f.read()
    return [os.readlink(b'/proc/%s/cwd' % front.encode()), line, '' if front == own else front]


def do_ports(a):
    """What of yours listens here: PORT, and the program's name."""
    if not PROC:
        mine, name = {}, b''
        for l in said('lsof', '-nP', '-a', '-u', str(os.getuid()), '-iTCP', '-sTCP:LISTEN', '-Fcn').split(b'\n'):
            if l[:1] == b'c':
                name = l[1:]
            elif l[:1] == b'n' and l.rsplit(b':', 1)[-1].isdigit():
                mine.setdefault(int(l.rsplit(b':', 1)[-1]), name)
        return [v for port in sorted(mine) for v in (port, mine[port])]
    mine, inode = {}, {}
    for t in ('/proc/net/tcp', '/proc/net/tcp6'):
        try:
            with open(t) as f:
                for line in f.readlines()[1:]:
                    c = line.split()
                    if c[3] == '0A' and int(c[7]) == os.getuid():
                        inode[c[9]] = int(c[1].rsplit(':', 1)[1], 16)
        except OSError:
            pass
    for p in procs():
        try:
            for fd in os.listdir('/proc/%s/fd' % p):
                l = os.readlink('/proc/%s/fd/%s' % (p, fd))
                if l.startswith('socket:[') and l[8:-1] in inode:
                    with open('/proc/%s/comm' % p) as f:
                        mine.setdefault(inode[l[8:-1]], f.read().strip())
        except OSError:
            continue
    out = []
    for port in sorted(set(inode.values())):
        out += [port, mine.get(port, '')]
    return out


QUICK = {
    'dir': None, 'stat': lambda a: [record(a[0])], 'part': do_part, 'write': do_write, 'delete': do_delete,
    'rename': do_rename, 'link': do_link, 'mkdir': do_mkdir, 'chmod': do_chmod, 'utime': do_utime, 'access': do_access,
    'real': lambda a: [os.path.realpath(a[0])], 'space': do_space, 'watch': do_watch, 'ping': lambda a: [], 'trash': do_trash,
}
SLOW = {'read': do_read, 'copy': do_copy, 'scan': do_scan, 'term': do_term, 'terms': do_terms, 'hub': do_hub, 'ports': do_ports, 'which': lambda a: [which(a[0])]}


def answer(rid, what, a):
    if what == 'dir':   # the names, then what changed while they were read: never the other way round
        with OUT, watch.lock:
            try:
                send([rid, 'ok'] + do_dir(a))
            except OSError as e:
                send([rid, 'err', e.errno or 0, e.strerror or str(e)])
            watch.tell()
        return
    try:
        if what in QUICK:
            r = QUICK[what](a)
        elif what in SLOW:
            r = SLOW[what](a)
        elif what == 'run':
            r = run(rid, a)
        else:
            raise OSError(errno.ENOSYS, 'unknown request ' + what)
        r = [rid, 'ok'] + r
    except OSError as e:
        r = [rid, 'err', e.errno or 0, e.strerror or str(e)]
    except Exception as e:
        r = [rid, 'err', 0, '%s: %s' % (type(e).__name__, e)]
    with OUT:
        watch.tell()
        send(r)


def main():
    import platform
    if watch.fd >= 0:
        t = threading.Thread(target=watch.run)
        t.daemon = True
        t.start()
    os.write(TO, b'\0eemacs-helper-1\0')
    try:
        import pwd
        me = pwd.getpwuid(os.getuid())
        user, home, sh = me.pw_name, me.pw_dir, me.pw_shell
    except Exception:
        user, home, sh = str(os.getuid()), os.path.expanduser('~'), '/bin/sh'
    os.environ.setdefault('SHELL', sh or '/bin/sh')
    send(['0', 'hello', home, user, platform.node(), platform.system(), platform.machine(), sh or '/bin/sh', os.getuid(),
          ' '.join(str(g) for g in [os.getgid()] + os.getgroups()), '1' if watch.fd >= 0 else '0'])
    t = threading.Thread(target=read_env)
    t.daemon = True
    t.start()
    while True:
        head = FROM.read(4)
        if len(head) < 4:
            break
        body = FROM.read(struct.unpack('>I', head)[0])
        f, at = [], 0
        while at < len(body):
            n = struct.unpack_from('>I', body, at)[0]
            f.append(body[at + 4:at + 4 + n])
            at += 4 + n
        rid, what = f[0], f[1].decode()
        if what == 'cancel':
            p = running.get(f[2])
            if p:
                try:
                    os.killpg(p.pid, signal.SIGTERM)
                except OSError:
                    pass
        elif what in QUICK:
            answer(rid, what, f[2:])
        else:
            t = threading.Thread(target=answer, args=(rid, what, f[2:]))
            t.daemon = True
            t.start()
    for p in list(running.values()):
        try:
            os.killpg(p.pid, signal.SIGHUP)
        except OSError:
            pass
    os._exit(0)


main()
