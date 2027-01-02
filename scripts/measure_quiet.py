#!/usr/bin/env python3
"""Measures how heavy a built PEROW is. Runs INSIDE the test container; start it with measure_quiet.sh.

Standard library only. The program is /app/perow, the virtual mouse and keyboard come from /tools/pointer.py.
Prints one JSON line with the result; everything else goes to files under /tmp.

Process roles: browser (the program itself), page (web processes), network, and whatever else it starts.
Processor time comes from /proc/<pid>/stat (steps of 10 ms). In the scroll and draw modes the program runs with
WAYLAND_DEBUG=1, which adds a little to the processor time of the browser process: compare like with like.
"""
import argparse, glob, http.server, json, os, shutil, signal, struct, subprocess, sys, threading, time

PORT = 8765
BASE = 'http://127.0.0.1:%d' % PORT
W, H = int(os.environ.get('W', 1280)), int(os.environ.get('H', 800))
TICK = os.sysconf('SC_CLK_TCK')
WL_LOG = '/tmp/wl.log'
hits = []


# ---------------------------------------------------------------- local pages
def document(title, body):
    return ('<!doctype html><meta charset="utf-8"><title>%s</title>%s' % (title, body)).encode()


LOADED = '<script>addEventListener("load",function(){fetch("/loaded")})</script>'


def make_pages(given):
    text = 'The quick brown fox jumps over the lazy dog and walks on through the quiet morning. '
    pages = {
        '/page': document('Ordinary page', '<h1>An ordinary page</h1>' + ''.join('<p>%s</p>' % (text * 3) for _ in range(20))
                          + '<a href="/page?link">a link</a>' + LOADED),
        # longer than 20 s of scrolling
        '/long': document('Long page', ''.join('<p>%d. %s</p>' % (i, text * 2) for i in range(12000)) + LOADED),
        '/moving': document('Moving page', '<style>#a{width:200px;height:200px;background:#c33;animation:s 2s linear infinite}'
                            '@keyframes s{to{transform:rotate(360deg)}}#b{position:relative;width:100px;height:100px;background:#36c}'
                            '</style><div id="a"></div><div id="b"></div><script>var b=document.getElementById("b");'
                            'function f(t){b.style.left=(t/4%800)+"px";requestAnimationFrame(f)}requestAnimationFrame(f)</script>'
                            + LOADED),
    }
    if given:
        with open(given, 'rb') as f:
            pages['/given'] = f.read() + LOADED.encode()
    return pages


def serve(pages):
    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            hits.append(self.path)
            body = pages.get(self.path.split('?')[0], b'')
            self.send_response(200)
            self.send_header('Content-Type', 'text/html; charset=utf-8')
            self.send_header('Content-Length', str(len(body)))
            self.send_header('Cache-Control', 'no-store')
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, *args):
            pass

    server = http.server.ThreadingHTTPServer(('127.0.0.1', PORT), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()


def wait_hit(what, since=0, seconds=30):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if what in hits[since:]:
            return True
        time.sleep(0.05)
    return False


# ---------------------------------------------------------------- processes
def read(path):
    try:
        with open(path, 'rb') as f:
            return f.read().decode(errors='replace')
    except OSError:
        return ''


def stat_fields(pid):
    s = read('/proc/%s/stat' % pid)
    return s[s.rfind(')') + 2:].split() if s else []


def role_of(pid):
    name = os.path.basename(read('/proc/%d/cmdline' % pid).split('\0')[0])
    for part, role in (('WebKitWebProcess', 'page'), ('WebKitNetworkProcess', 'network'), ('WebKitGPUProcess', 'gpu')):
        if part in name:
            return role
    return name or 'other'


def processes(browser):
    """{pid: role} of the program and everything it started."""
    parent = {}
    for entry in os.listdir('/proc'):
        if entry.isdigit():
            f = stat_fields(entry)
            if f and f[0] != 'Z':
                parent[int(entry)] = int(f[1])
    found = {browser: 'browser'} if browser in parent else {}
    for pid in parent:
        role = role_of(pid)
        up = pid
        while up in parent and up != browser:
            up = parent[up]
        if pid != browser and (up == browser or role in ('page', 'network', 'gpu')):
            found[pid] = role
    return found


def snapshot(browser):
    """{pid: (role, processor ms, {tid: voluntary context switches})}"""
    out = {}
    for pid, role in processes(browser).items():
        f = stat_fields(pid)
        if not f:
            continue
        switches = {}
        for tid in glob.glob('/proc/%d/task/*' % pid):
            for line in read(tid + '/status').splitlines():
                if line.startswith('voluntary_ctxt_switches:'):
                    switches[int(os.path.basename(tid))] = int(line.split()[1])
        out[pid] = (role, (int(f[11]) + int(f[12])) * 1000 // TICK, switches)
    return out


def usage(before, after, browser):
    roles = {}
    main_thread = 0
    for pid, (role, ms, switches) in after.items():
        old = before.get(pid, (role, 0, {}))
        r = roles.setdefault(role, {'processes': 0, 'cpu_ms': 0, 'voluntary_switches': 0})
        r['processes'] += 1
        r['cpu_ms'] += ms - old[1]
        r['voluntary_switches'] += sum(max(0, n - old[2].get(t, 0)) for t, n in switches.items())
        if pid == browser:
            main_thread = max(0, switches.get(pid, 0) - old[2].get(pid, 0))
    return {'roles': roles, 'browser_main_thread_switches': main_thread}


def memory(browser):
    roles = {}
    for pid, role in processes(browser).items():
        values = {}
        for line in read('/proc/%d/smaps_rollup' % pid).splitlines():
            parts = line.split()
            if len(parts) == 3 and parts[2] == 'kB':
                values[parts[0].rstrip(':')] = int(parts[1])
        r = roles.setdefault(role, {'processes': 0, 'pss_mb': 0.0, 'private_mb': 0.0, 'unreadable': 0})
        r['processes'] += 1
        r['unreadable'] += 0 if values else 1
        r['pss_mb'] += values.get('Pss', 0) / 1024
        r['private_mb'] += (values.get('Private_Clean', 0) + values.get('Private_Dirty', 0)) / 1024
    for r in roles.values():
        r['pss_mb'], r['private_mb'] = round(r['pss_mb'], 1), round(r['private_mb'], 1)
        if not r['unreadable']:
            del r['unreadable']
    return roles


# ---------------------------------------------------------------- desktop and program
def start_desktop(hz):
    env = os.environ
    env.update(HOME='/tmp/home', XDG_RUNTIME_DIR='/tmp/run', XDG_DATA_HOME='/tmp/home/data', XDG_CONFIG_HOME='/tmp/home/config',
               LANG='C.UTF-8', WLR_BACKENDS='headless', WLR_LIBINPUT_NO_DEVICES='1', WLR_RENDERER='pixman',
               LIBGL_ALWAYS_SOFTWARE='1', WLR_HEADLESS_OUTPUTS='1', SWAYSOCK='/tmp/run/sway.sock')
    os.makedirs(env['XDG_RUNTIME_DIR'], mode=0o700, exist_ok=True)
    os.makedirs(env['XDG_CONFIG_HOME'], exist_ok=True)
    mode = 'mode --custom %dx%d@%dHz' % (W, H, hz)
    with open('/tmp/sway.conf', 'w') as f:
        f.write('output HEADLESS-1 %s\ndefault_border none\nxwayland disable\n' % mode)
    subprocess.Popen(['sway', '-c', '/tmp/sway.conf'], stdout=open('/tmp/sway.log', 'wb'), stderr=subprocess.STDOUT)
    for _ in range(50):
        sockets = [p for p in glob.glob('/tmp/run/wayland-*') if not p.endswith('.lock')]
        if sockets:
            break
        time.sleep(0.2)
    else:
        raise RuntimeError('no compositor: ' + read('/tmp/sway.log')[-2000:])
    env['WAYLAND_DISPLAY'] = os.path.basename(sockets[0])
    env.update(GDK_BACKEND='wayland', PEROW_LAUNCHED='1', PEROW_MOCK_CAPTURE='1')


def swaymsg(*args):
    return subprocess.run(['swaymsg'] + list(args), capture_output=True, text=True).stdout


def load_input():
    """The virtual pointer and keyboard of pointer.py, used in this process (its last line would start its own loop)."""
    source = read('/tools/pointer.py').rstrip()
    if not source.endswith('\nmain()'):
        raise RuntimeError('pointer.py does not end as expected')
    names = {'__name__': 'pointer'}
    exec(compile(source[:-len('main()')], 'pointer.py', 'exec'), names)
    return names


class Browser:
    def __init__(self, url=None, config=(), debug=False):
        shutil.rmtree('/tmp/home', ignore_errors=True)
        self.data = '/tmp/home/data/perow'
        os.makedirs(self.data)
        os.makedirs('/tmp/home/config')
        with open(self.data + '/config.ini', 'w') as f:
            f.write(''.join(line + '\n' for line in ('beta_reskins_prompted=1', 'ai_autoopen_shown=1') + tuple(config)))
        env = dict(os.environ)
        if debug:
            env['WAYLAND_DEBUG'] = '1'
        self.log = WL_LOG if debug else '/tmp/browser.log'
        self.proc = subprocess.Popen(['/app/perow'] + ([url] if url else []), env=env, cwd='/app',
                                     stdout=open(self.log, 'wb'), stderr=subprocess.STDOUT)
        self.pid = self.proc.pid
        end = time.monotonic() + 30
        while '"pid": %d,' % self.pid not in swaymsg('-t', 'get_tree'):
            self.check()
            if time.monotonic() > end:
                raise RuntimeError('no window after 30 s')
            time.sleep(0.2)
        time.sleep(3)
        self.input = load_input()
        self.pointer = self.input['Pointer']()

    def check(self):
        if self.proc.poll() is not None:
            tail = read(self.log)[-2000:]
            raise RuntimeError('the browser ended with code %s: %s' % (self.proc.returncode, tail))

    def hide(self):
        swaymsg('[pid=%d] move container to workspace 2' % self.pid)
        time.sleep(0.5)

    def ctrl(self, key):
        self.pointer.keys(['-M', 'ctrl', '-k', key, '-m', 'ctrl'])

    def open_tab(self, path):
        """Ctrl+T, type the address, Return; done when the local server was asked for it."""
        for _ in range(2):
            since = len(hits)
            self.ctrl('t')
            self.pointer.typetext(BASE + path)
            self.pointer.keys(['-k', 'Return'])
            if wait_hit(path, since, 10):
                return
            self.check()
        raise RuntimeError('a new tab did not load ' + path)

    def close(self):
        self.proc.terminate()
        try:
            self.proc.wait(20)
        except subprocess.TimeoutExpired:
            self.proc.kill()
            self.proc.wait()
        for pid, role in processes(self.pid).items():
            if role in ('page', 'network', 'gpu'):
                try:
                    os.kill(pid, signal.SIGKILL)
                except OSError:
                    pass


def open_page(path, **kw):
    since = len(hits)
    b = Browser(BASE + path, **kw)
    if not wait_hit('/loaded', since, 60):
        raise RuntimeError('the page did not finish loading: ' + path)
    return b


# ---------------------------------------------------------------- pictures on screen
def milliseconds(stamp):
    """libwayland writes "milliseconds.micro" or, in newer versions, the clock time "HH:MM:SS.micro"."""
    if ':' not in stamp:
        return float(stamp)
    hours, minutes, seconds = stamp.split(':')
    return (int(hours) * 3600 + int(minutes) * 60 + float(seconds)) * 1000


def picture_times(log, start):
    """Times (ms) of the commits of the main window surface that carry a new buffer, from offset `start` of the log on."""
    import re
    line = re.compile(r'^\[\s*([\d.:]+)\]\s*(?:\{[^}]*\}\s*)?(->\s*)?(\w+)[@#](\d+)\.(\w+)\((.*)\)\s*$')
    obj = re.compile(r'(\w+)[@#](\d+)')
    roles, toplevel, attached, pictures = {}, set(), {}, {}
    offset = 0
    with open(log, 'rb') as f:
        for raw in f:
            here, offset = offset, offset + len(raw)
            m = line.match(raw.decode(errors='replace'))
            if not m or not m.group(2):  # requests of the program only
                continue
            when, _, kind, number, call, args = m.groups()
            if call == 'get_xdg_surface':
                found = dict(obj.findall(args))
                if 'xdg_surface' in found and 'wl_surface' in found:
                    roles[found['xdg_surface']] = found['wl_surface']
            elif kind == 'xdg_surface' and call == 'get_toplevel' and number in roles:
                toplevel.add(roles[number])
            elif kind == 'wl_surface' and call == 'attach':
                attached[number] = 'wl_buffer' in args
            elif kind == 'wl_surface' and call == 'commit':
                if attached.pop(number, False) and here >= start:
                    pictures.setdefault(number, []).append(milliseconds(when))
    main = [pictures[s] for s in toplevel if s in pictures]
    if not toplevel:
        raise RuntimeError('no window surface found in the WAYLAND_DEBUG output')
    return max(main, key=len) if main else []


def gaps_report(times, hz):
    gaps = sorted(b - a for a, b in zip(times, times[1:]) if b >= a)
    picture = 1000.0 / hz
    at = lambda q: round(gaps[min(len(gaps) - 1, int(q * len(gaps)))], 2) if gaps else None
    return {'pictures': len(times), 'median_ms': at(0.5), 'p95_ms': at(0.95), 'longest_ms': round(gaps[-1], 2) if gaps else None,
            'gaps_over_1_5': sum(g > 1.5 * picture for g in gaps), 'gaps_over_2': sum(g > 2 * picture for g in gaps)}


# ---------------------------------------------------------------- modes
def mode_rest(a):
    b = open_page('/given') if a.page else Browser()
    if a.hidden:
        b.hide()
    time.sleep(15)
    before = snapshot(b.pid)
    time.sleep(60)
    b.check()
    after = snapshot(b.pid)
    b.close()
    return dict(usage(before, after, b.pid), seconds=60, hidden=a.hidden, page='given' if a.page else 'start')


def mode_memory(a):
    counts = sorted(set(a.numbers or [1, 8, 30]))
    if counts[0] < 1:
        raise RuntimeError('memory needs numbers from 1 up')
    b = open_page('/page?0')
    opened, result = 1, {}
    for n in counts:
        while opened < n:
            b.open_tab('/page?%d' % opened)
            opened += 1
        time.sleep(10)
        b.check()
        result[str(n)] = memory(b.pid)
    b.close()
    return {'tabs': result}


def mode_tabs(a):
    total = a.numbers[0] if a.numbers else 20
    b = open_page('/page?0')
    private = lambda: (time.sleep(10), b.check(), memory(b.pid)['browser']['private_mb'])[2]
    result = {'n': total, 'browser_private_mb_start': private()}
    for i in range(1, total + 1):
        since = len(hits)
        b.open_tab('/page?%d' % i)
        wait_hit('/loaded', since, 10)
        b.ctrl('w')
        if i == total // 2:
            result['browser_private_mb_half'] = private()
    result['browser_private_mb_end'] = private()
    result['processes_end'] = {role: r['processes'] for role, r in memory(b.pid).items()}
    b.close()
    return result


def mode_scroll(a):
    b = open_page('/long', debug=True)
    p, message, now = b.pointer, b.input['message'], b.input['now']
    p.move(W // 2, H // 2)
    time.sleep(3)
    start = os.path.getsize(WL_LOG)
    before = snapshot(b.pid)
    begin = time.monotonic()
    for i in range(20 * 60):
        time.sleep(max(0, begin + i / 60 - time.monotonic()))
        per = 15 * 256
        p.send(message(7, 5, struct.pack('<I', 0)) + message(7, 3, struct.pack('<IIi', now(), 0, per))
               + message(7, 7, struct.pack('<IIii', now(), 0, per, 1)) + message(7, 4))
    seconds = time.monotonic() - begin
    after = snapshot(b.pid)
    times = picture_times(WL_LOG, start)
    b.check()
    b.close()
    return dict(gaps_report(times, a.hz), hz=a.hz, seconds=round(seconds, 1), **usage(before, after, b.pid))


def mode_draw(a):
    b = open_page('/given' if a.page else '/moving', debug=True)
    if a.hidden:
        b.hide()
    time.sleep(5)
    start = os.path.getsize(WL_LOG)
    before = snapshot(b.pid)
    time.sleep(20)
    after = snapshot(b.pid)
    times = picture_times(WL_LOG, start)
    b.check()
    b.close()
    return dict({'hz': a.hz, 'hidden': a.hidden, 'seconds': 20, 'pictures_per_second': round(len(times) / 20, 1)},
                **usage(before, after, b.pid))


def profile_state(data):
    """What a run left in the profile folder: lock-like files, and the saved tabs as recovery would read them."""
    files = sorted(os.path.relpath(os.path.join(d, n), data) for d, _, names in os.walk(data) for n in names)
    locks = [f for f in files if 'lock' in os.path.basename(f).lower() or f.endswith('.tmp')]
    state = {f: read(os.path.join(data, f)) for f in files
             if f in ('open-tabs.txt', 'closed-tabs.txt') or f.startswith('sessions' + os.sep)}
    return locks, state


def end_run(how):
    b = open_page('/page?a', config=('restore_tabs=1',))
    b.open_tab('/page?b')
    time.sleep(3)
    b.check()
    begin = time.monotonic()
    if how is None:
        swaymsg('[pid=%d] kill' % b.pid)  # asks the window to close, as its close button does
    else:
        b.proc.send_signal(how)
    try:
        code = b.proc.wait(30)
        seconds = round(time.monotonic() - begin, 2)
    except subprocess.TimeoutExpired:
        code, seconds = None, None
    locks, state = profile_state(b.data)
    b.close()
    return {'seconds': seconds, 'exit': code, 'lock_files': locks}, state


def mode_end(a):
    close, wanted = end_run(None)
    result = {'window_close': dict(close, saved=sorted(wanted))}
    for how in (signal.SIGTERM, signal.SIGINT, signal.SIGHUP):
        one, state = end_run(how)
        one['state_as_after_close'] = state == wanted
        if state != wanted:
            one['differs'] = sorted(f for f in set(state) | set(wanted) if state.get(f) != wanted.get(f))
        result[how.name] = one
    return result


def main():
    parser = argparse.ArgumentParser(prog='measure_quiet')
    parser.add_argument('mode', choices=['rest', 'memory', 'tabs', 'scroll', 'draw', 'end'])
    parser.add_argument('numbers', nargs='*', type=int)
    parser.add_argument('--hidden', action='store_true')
    parser.add_argument('--page')
    parser.add_argument('--hz', type=int, default=60)
    a = parser.parse_args()
    start_desktop(a.hz)
    serve(make_pages(a.page))
    result = globals()['mode_' + a.mode](a)
    print(json.dumps(dict({'mode': a.mode}, **result), separators=(',', ':')), flush=True)


try:
    main()
except RuntimeError as e:
    print('measure_quiet: %s' % e, file=sys.stderr)
    sys.exit(1)
