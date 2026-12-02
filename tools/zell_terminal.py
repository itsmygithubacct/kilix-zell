"""Neuronte PTY frames shared with Zell's native floating terminal."""
import importlib.util
import mmap
import os
from pathlib import Path
import select
import signal
import struct
import sys
import time

from zell_update import COMMAND
import zell_debug

HEADER_SIZE = 32
MAX_WIDTH, MAX_HEIGHT = 1200, 640
BUFFER_SIZE = HEADER_SIZE + MAX_WIDTH * MAX_HEIGHT * 4


def load_display():
    root = Path(os.environ.get('GPU_TERMINAL_HOME', Path.home()/'.local/gpu_terminal'))
    override = os.environ.get('KILIX_ZELL_NEURONTE_DISPLAY')
    paths = [Path(override).expanduser()] if override else [
        Path(__file__).resolve().parents[1]/'libexec/neuronte-display/neuronte_display.py',
        Path(os.environ.get('GPU_TERMINAL_SOURCE_HOME', Path.home()/'gpu_terminal')) /
        'kilix-modules/neuronte-display/neuronte_display.py',
        Path.home()/'gpu_terminal/kilix-modules/neuronte-display/neuronte_display.py',
        root/'kilix-modules/neuronte-display/neuronte_display.py',
        Path(__file__).resolve().parents[3]/'kilix-modules/neuronte-display/neuronte_display.py',
    ]
    for path in paths:
        if path.is_dir():
            path = path/'neuronte_display.py'
        if path.is_file():
            spec = importlib.util.spec_from_file_location('zell_neuronte_display', path)
            module = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(module)
            return module
    raise RuntimeError('Neuronte display is unavailable. Set KILIX_ZELL_NEURONTE_DISPLAY to neuronte_display.py.')


def renderer_paths():
    app = Path(__file__).resolve().parents[1]
    home = Path(os.environ.get('NEURONTE_HOME') or Path.home()/'projects/neuronte-v2')
    weights = app/'weights/neuronte-split-v9.nrt'
    library = app/'lib/libneuronte.so'
    return (Path(os.environ.get('ZELL_NEURONTE_WEIGHTS') or (weights if weights.is_file() else home/'weights/neuronte-split-v9.nrt')),
            Path(os.environ.get('ZELL_NEURONTE_LIBRARY') or (library if library.is_file() else home/'build/libneuronte.so')))


def dimensions(shared):
    cols, rows = struct.unpack_from('<II', shared)
    return max(20, min(150, cols)), max(8, min(40, rows))


def publish_frame(shared, frame):
    # Native little-endian ARGB is stored as B, G, R, A bytes.
    import numpy as np
    height, width, channels = frame.shape
    if channels != 3 or width > MAX_WIDTH or height > MAX_HEIGHT:
        raise ValueError('Terminal frame exceeds the shared surface')
    pixels = np.empty((height, width, 4), dtype=np.uint8)
    pixels[:, :, :3] = frame[:, :, ::-1]
    pixels[:, :, 3] = 255
    payload = pixels.tobytes()
    sequence = (struct.unpack_from('<I', shared, 16)[0] + 1) | 1
    struct.pack_into('<I', shared, 16, sequence & 0xffffffff)
    shared[HEADER_SIZE:HEADER_SIZE + len(payload)] = payload
    struct.pack_into('<II', shared, 8, width, height)
    struct.pack_into('<I', shared, 16, (sequence + 1) & 0xffffffff)


class TermModes:
    """The DEC private modes a program set, read from what it writes.

    The terminal state itself is Ghostty's; Zell only needs the modes that
    change what a key or a click must send: cursor keys (1), mouse reporting
    (1000 press/release, 1002 with drag, 1003 any motion) and SGR mouse
    coordinates (1006). Sequences split across reads are kept until whole."""
    TRACKED = (1, 1000, 1002, 1003, 1006)

    def __init__(self):
        self.on = set()
        self.tail = b''

    def see(self, data):
        data = self.tail + data
        self.tail = b''
        at = 0
        while True:
            start = data.find(b'\x1b[?', at)
            if start < 0:
                break
            end = start + 3
            while end < len(data) and data[end] in b'0123456789;':
                end += 1
            if end >= len(data):
                self.tail = data[start:][-32:]
                break
            if data[end] in b'hl':
                for part in data[start + 3:end].split(b';'):
                    if part.isdigit() and int(part) in self.TRACKED:
                        (self.on.add if data[end] == ord('h') else self.on.discard)(int(part))
            at = end + 1
        if data.endswith(b'\x1b') or data.endswith(b'\x1b['):
            self.tail = data[-2:] if data.endswith(b'\x1b[') else data[-1:]
        if b'\x1bc' in data:  # a full reset
            self.on.clear()

    @property
    def mouse(self):
        return bool(self.on & {1000, 1002, 1003})


# Cursor keys Zell sends in normal mode, and their application-mode forms.
_CURSOR = {b'\x1b[A': b'\x1bOA', b'\x1b[B': b'\x1bOB', b'\x1b[C': b'\x1bOC',
           b'\x1b[D': b'\x1bOD', b'\x1b[H': b'\x1bOH', b'\x1b[F': b'\x1bOF'}
# Zell's pointer events, in band: ESC _ zm;button;col;row;M|m ESC \, in cells
# of the whole window from 1. A keyboard never sends an APC string.
_MOUSE = b'\x1b_zm;'


def encode_mouse(button, col, row, press, modes):
    """The report a program asked for, or b'' when it asked for none."""
    if not modes.mouse or col < 1 or row < 1:
        return b''
    motion = bool(button & 32)
    if motion and not (1003 in modes.on or (1002 in modes.on and (button & 3) != 3)):
        return b''
    if 1006 in modes.on:
        return b'\x1b[<%d;%d;%d%s' % (button, col, row, b'M' if press else b'm')
    if col > 223 or row > 223:
        return b''
    return b'\x1b[M' + bytes([32 + (button if press else 3), 32 + col, 32 + row])


def translate_input(raw, modes, origin=(0, 0)):
    """Keys and clicks as the program asked for them: cursor keys in
    application mode, pointer events moved to its pane and encoded or dropped."""
    out = bytearray()
    at = 0
    while at < len(raw):
        if raw.startswith(_MOUSE, at):
            end = raw.find(b'\x1b\\', at)
            if end < 0:
                break
            try:
                fields = raw[at + len(_MOUSE):end].decode('ascii').split(';')
                button, col, row = (int(v) for v in fields[:3])
                press = fields[3] == 'M'
            except (ValueError, IndexError, UnicodeDecodeError):
                at = end + 2
                continue
            out += encode_mouse(button, col - origin[0], row - origin[1], press, modes)
            at = end + 2
            continue
        if 1 in modes.on and raw[at:at + 3] in _CURSOR:
            out += _CURSOR[raw[at:at + 3]]
            at += 3
            continue
        out.append(raw[at])
        at += 1
    return bytes(out)


def forward_input(pending, data, pane, modes=None, origin=(0, 0)):
    """Consume every complete K frame; retain only an incomplete wire frame."""
    pending.extend(data)
    while b'\n' in pending:
        line, _, rest = pending.partition(b'\n')
        pending[:] = rest
        if line[:1] != b'K':
            continue
        try:
            raw = bytes.fromhex(line[1:].decode('ascii'))
        except (ValueError, UnicodeDecodeError):
            continue
        if modes is not None:
            raw = translate_input(raw, modes, origin)
        if raw:
            pane.send(raw)
    if len(pending) > 131072:
        raise RuntimeError('Terminal input frame is too large')


def suit_masks(cw=8, ch=16):
    """Card suits drawn for the cell, for weights that have no masks for them:
    solid and outlined spade, heart, diamond and club."""
    import numpy as np
    shapes = {
        0x2660: ['...#....', '..###...', '.#####..', '#######.', '#######.', '.##.##..', '...#....', '..###...'],
        0x2665: ['.##.##..', '#######.', '#######.', '#######.', '.#####..', '..###...', '...#....', '........'],
        0x2666: ['...#....', '..###...', '.#####..', '#######.', '.#####..', '..###...', '...#....', '........'],
        0x2663: ['..###...', '..###...', '##.#.##.', '#######.', '##.#.##.', '...#....', '..###...', '........'],
    }
    masks = {}
    for scalar, rows in shapes.items():
        small = np.array([[255 if c == '#' else 0 for c in row] for row in rows], np.uint8)
        mask = np.zeros((ch, cw), np.uint8)
        top = max(0, (ch - len(rows)) // 2)
        mask[top:top + len(rows), :min(cw, 8)] = small[:, :min(cw, 8)]
        masks[scalar] = mask
        hollow = mask.copy()
        inner = (mask[1:-1, 1:-1] > 0) & (mask[:-2, 1:-1] > 0) & (mask[2:, 1:-1] > 0) & \
                (mask[1:-1, :-2] > 0) & (mask[1:-1, 2:] > 0)
        hollow[1:-1, 1:-1][inner] = 0
        # U+2664 white spade, U+2661 white heart, U+2662 white diamond, U+2667 white club
        masks[{0x2660: 0x2664, 0x2665: 0x2661, 0x2666: 0x2662, 0x2663: 0x2667}[scalar]] = hollow
    for mask in masks.values():
        mask.setflags(write=False)
    return masks


class SuitMasks:
    """A mask cache that draws the card suits itself and asks Neuronte for the rest."""
    def __init__(self, cache):
        self.cache = cache
        self.cw, self.ch = cache.cw, cache.ch
        self.suits = suit_masks(cache.cw, cache.ch)

    def get(self, scalar):
        return self.suits[scalar] if scalar in self.suits else self.cache.get(scalar)

    def infer(self, scalar):
        return self.suits[scalar] if scalar in self.suits else self.cache.infer(scalar)

    def close(self):
        self.cache.close()


def make_workspace(display, cols, rows, command, title='OS update / keyboard goes to terminal / Ctrl-C interrupts',
                   bare=False):
    """The floating terminal's workspace. A bare one (a game) gives its one
    pane every row but the status line: no tab bar or pane title."""
    class FloatingWorkspace(display.Workspace):
        def layout(self, tab=None):
            if not bare:
                return super().layout(tab)
            tab = self.current if tab is None else tab
            for pane in tab['panes']:
                pane.resize(self.cols, max(1, self.rows - 1))
            return [(0, -1, self.cols, self.rows)]

        def origin(self):
            """The selected pane's first cell, in window cells from 0."""
            return (0, 0) if bare else (0, 2)

        def resize(self, cols, rows):
            # The upstream presenter enforces 18 rows, but its layout supports
            # a smaller single pane in this embedded surface.
            if rows >= 18:
                return super().resize(cols, rows)
            self.cols, self.rows = cols, rows
            for tab in self.tabs:
                self.layout(tab)

        def grid(self):
            if bare:
                pane = self.selected
                cells, cursor = pane.terminal.snapshot()
                records = list(cells[:self.cols * (self.rows - 1)])
                records += [(32, display.FG, display.BG, 0)] * (self.cols * self.rows - len(records))
                records[-self.cols:] = [(ord(c), display.FG, 0x1d4a32, 0)
                                        for c in title[:self.cols].ljust(self.cols)]
                return records
            records = super().grid()
            label = title
            records[-self.cols:] = [(ord(c), display.FG, 0x263448, 0)
                                    for c in label[:self.cols].ljust(self.cols)]
            return records
    return FloatingWorkspace(cols, rows, 8, 16, command)


def window_payload(window_title=None, game=False):
    """The T frame: empty for a plain terminal named by its station, else
    '1' for a game window or '0', then the window's title."""
    if not window_title and not game:
        return ''
    return ('1' if game else '0') + ''.join(c for c in (window_title or '') if c.isprintable())[:95]


def terminal_loop(ui, command, title=None, sensitive=False, window_title=None, game=False, unset_env=()):
    """Run command in Zell's floating terminal until it exits.

    window_title names the window; a game window (game=True) has no tab bar,
    takes the mouse and closes on a double Escape (Zell handles that key);
    unset_env drops variables from the program's environment."""
    workspace = cache = shared = None
    old_signals = {}

    def disconnected(_signum, _frame):
        raise EOFError

    try:
        if not ui.DIALOGUE:
            raise RuntimeError('The floating terminal requires the native room interface.')
        for sig in (signal.SIGTERM, signal.SIGHUP, signal.SIGINT):
            old_signals[sig] = signal.signal(sig, disconnected)
        fd = int(os.environ['ZELL_TERMINAL_FD'])
        os.set_inheritable(fd, False)
        shared = mmap.mmap(fd, BUFFER_SIZE)
        display = load_display()
        cache_dir = Path(os.environ.get('XDG_CACHE_HOME', Path.home()/'.cache'))/'neuronte-display'
        weights, library = renderer_paths()
        cache = SuitMasks(display.MaskCache(weights, library, cache_dir, 8, 16))
        renderer = display.Renderer(cache)
        cols, rows = dimensions(shared)
        saved = {name: os.environ.pop(name) for name in unset_env if name in os.environ}
        try:
            workspace = (make_workspace(display, cols, rows, command, title=title, bare=game) if title
                         else make_workspace(display, cols, rows, command, bare=game))
        finally:
            os.environ.update(saved)
        modes = TermModes()
        for pane in workspace.panes():
            feed = pane.terminal.feed
            pane.terminal.feed = lambda data, feed=feed: (modes.see(data), feed(data))[1]
        if not sensitive:
            zell_debug.log('terminal.opened', cols=cols, rows=rows, command=command, display=display.__file__)
        input_fd = ui.DIALOGUE.reader.fileno()
        pending = bytearray()
        ui.DIALOGUE.send('T', window_payload(window_title, game))
        dirty, next_frame = True, 0.0
        while True:
            requested = dimensions(shared)
            if requested != (workspace.cols, workspace.rows):
                workspace.resize(*requested)
                dirty = True
            # Poll the PTY independently of the 10 Hz rendering limit.
            dirty = workspace.poll(0.01, keyboard=False) or dirty
            if select.select([input_fd], [], [], 0)[0]:
                data = os.read(input_fd, 65536)
                if not data:
                    raise EOFError
                forward_input(pending, data, workspace.selected, modes, workspace.origin())
            now = time.monotonic()
            if dirty and now >= next_frame:
                publish_frame(shared, renderer.render(workspace.grid(), workspace.cols, workspace.rows))
                dirty = False
                next_frame = time.monotonic() + 0.1
            pane = workspace.selected
            if pane.exit_status is not None and pane.fd is None:
                # Wait for the next frame slot so even the final render is capped.
                if dirty:
                    continue
                zell_debug.log('terminal.command_exited', status=pane.exit_status)
                return pane.exit_status
    except EOFError:
        zell_debug.log('terminal.closed_by_room')
        return None
    except (OSError, ValueError, RuntimeError, ImportError, KeyError):
        if not sensitive:
            zell_debug.error('terminal.failed')
        # Stop the PTY before waiting for acknowledgement of a failed surface.
        if workspace is not None:
            workspace.close()
            workspace = None
        # Never include arbitrary terminal data or input in the dialogue protocol.
        where = None if sensitive else zell_debug.path()
        ui.page_text('Could not open or continue the floating Neuronte terminal. '
                     'Check the Neuronte display library, weights, and shared surface configuration.'
                     + (f' What went wrong is in {where}.' if where else ''))
        return None
    finally:
        if workspace is not None:
            workspace.close()
        if cache is not None:
            cache.close()
        if shared is not None:
            if sensitive:
                # The renderer's output may include a recovery code. Remove
                # every shared frame before the surface is handed back.
                shared[8:] = b'\0' * (BUFFER_SIZE - 8)
            shared.close()
        for sig, handler in old_signals.items():
            signal.signal(sig, handler)


def run_update(ui):
    choice = ui.choose('Update the OS?\n' + COMMAND +
                       '\nType your sudo password only in the floating terminal.',
                       [('Run OS update', 'run'), ('Cancel', None)])
    zell_debug.log('update.confirmation', choice=choice)
    if choice != 'run':
        return None
    return terminal_loop(ui, command=[sys.executable, str(Path(__file__).with_name('zell_update.py'))])
