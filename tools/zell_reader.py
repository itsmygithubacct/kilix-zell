"""The Librarian's reader: documents open in kilix-pdf, where you left off.

PDFs open in kilix-pdf-viewer in a Kilix tab. Other formats (EPUB, DOCX, ODT,
RTF, HTML, DjVu, MOBI, AZW3) are converted to a cached PDF once, with whichever
converter is installed, and then open the same way. Text and Markdown keep the
quick preview. The viewer records the page you quit on, so the Librarian can
offer to continue reading there. Recently read documents are remembered by
path only; originals are never moved or changed.
"""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import time

PDF = '.pdf'
TEXT = {'.txt', '.md'}
# Converters, tried in order; each is (program, argv builder, suffixes).
CONVERTERS = (
    ('ebook-convert', lambda src, out: ['ebook-convert', str(src), str(out)],
     {'.epub', '.mobi', '.azw3', '.docx', '.odt', '.rtf', '.html'}),
    ('soffice', lambda src, out: ['soffice', '--headless', '--convert-to', 'pdf', '--outdir', str(out.parent), str(src)],
     {'.docx', '.odt', '.rtf', '.html'}),
    ('pandoc', lambda src, out: ['pandoc', str(src), '-o', str(out)],
     {'.epub', '.docx', '.odt', '.rtf', '.html'}),
    ('ddjvu', lambda src, out: ['ddjvu', '-format=pdf', str(src), str(out)], {'.djvu'}),
)
RECENT = 12
KIND_LABEL = {'.pdf': 'PDF', '.epub': 'EPUB', '.txt': 'Text', '.md': 'Markdown', '.djvu': 'DjVu',
              '.mobi': 'MOBI', '.azw3': 'Kindle', '.docx': 'Word', '.odt': 'ODT', '.rtf': 'RTF', '.html': 'HTML'}


def viewer(which=None, environ=None):
    """The kilix-pdf viewer command: KILIX_PDF_VIEWER, then kilix-pdf-viewer
    on PATH, then the catalog app. The second item says whether it takes
    --page/--save-page (the catalog's pinned build may predate them)."""
    which, environ = which or shutil.which, os.environ if environ is None else environ
    configured = environ.get('KILIX_PDF_VIEWER')
    if configured and Path(configured).is_file() and os.access(configured, os.X_OK):
        return [configured], True
    found = which('kilix-pdf-viewer')
    if found:
        return [found], True
    if which('kilix'):
        return ['kilix', 'app', 'run', 'kilix-pdf', '--'], False
    return None, False


def key(path):
    return hashlib.sha256(str(path).encode()).hexdigest()[:24]


def reading_dir(base):
    return Path(base) / 'reading'


def saved_page(base, path):
    try:
        value = int((reading_dir(base) / (key(path) + '.page')).read_text().strip())
    except (OSError, ValueError):
        return None
    return value if value >= 1 else None


def converter_for(path, which=None):
    which = which or shutil.which
    suffix = Path(path).suffix.lower()
    for program, build, suffixes in CONVERTERS:
        if suffix in suffixes and which(program):
            return program, build
    return None, None


def converted_pdf(base, path, which=None, run=None):
    """A cached PDF made from `path`, rebuilt when the original changes.
    Returns (pdf path, None) or (None, reason)."""
    path, run = Path(path), run or subprocess.run
    program, build = converter_for(path, which)
    if not program:
        return None, (f'No converter for {KIND_LABEL.get(path.suffix.lower(), path.suffix)} files is installed. '
                      'Install calibre (ebook-convert), LibreOffice or pandoc with the Merchant.')
    cache = Path(base) / 'library-pdf'
    cache.mkdir(parents=True, exist_ok=True, mode=0o700)
    target = cache / (key(path) + '.pdf')
    try:
        if target.is_file() and target.stat().st_mtime >= path.stat().st_mtime:
            return target, None
    except OSError as error:
        return None, str(error)
    out = cache / (key(path) + '.tmp.pdf') if program != 'soffice' else cache / (path.stem + '.pdf')
    result = run(build(path, out), capture_output=True, text=True, timeout=600, check=False)
    if result.returncode or not out.is_file():
        detail = ((result.stderr or result.stdout or '').strip().splitlines() or ['no detail'])[-1]
        return None, f'{program} could not convert {path.name}: {detail}'
    os.replace(out, target)
    return target, None


def remember(ui, kind, path):
    """Put `path` first in the recently read list."""
    library = ui.zell_library.Library(ui, kind)
    library.touch(str(path))


def describe(base, path):
    """'Title · PDF · page 12' for menus; marks missing files."""
    path = Path(path)
    parts = [path.stem.replace('_', ' '), KIND_LABEL.get(path.suffix.lower(), path.suffix.lstrip('.').upper())]
    page = saved_page(base, path)
    if page:
        parts.append(f'page {page}')
    if not path.is_file():
        parts.append('missing')
    return ' · '.join(parts)


def open_document(ui, path, *, from_start=False, kind='documents'):
    """Open one library document. Returns a short status line."""
    path = Path(path)
    if not path.is_file():
        ui.page_text('This file is unavailable. Reconnect its disk or add the new location.')
        return 'missing'
    suffix = path.suffix.lower()
    if suffix in TEXT:
        remember(ui, kind, path)
        ui.open_file(path)
        return 'text'
    target = path
    if suffix != PDF:
        print(f'Preparing {path.name} for kilix-pdf...')
        target, reason = converted_pdf(ui.BASE, path)
        if not target:
            ui.page_text(reason + '\n\nYou can still open the original with your desktop application.')
            if ui.choose(path.name, [('Open with the desktop application', 'xdg')]) == 'xdg':
                ui.run(['xdg-open', str(path)], pause=False)
            return 'unconverted'
    command, resumable = viewer()
    if not command:
        ui.page_text('kilix-pdf is not installed. Install it from the Merchant (Software and models).')
        return 'no-viewer'
    argv = list(command)
    if resumable:
        state = reading_dir(ui.BASE)
        state.mkdir(parents=True, exist_ok=True, mode=0o700)
        page = None if from_start else saved_page(ui.BASE, path)
        if page:
            argv += ['--page', str(page)]
        argv += ['--save-page', str(state / (key(path) + '.page'))]
    argv += ['--', str(target)] if command[-1] != '--' else [str(target)]
    remember(ui, kind, path)
    ui.open_tab(argv, title='Library / ' + path.stem[:40])
    return 'opened'


def npc_command(environ=None):
    """kilix-npc-llm's program, found as Byte finds it: ZELL_BYTE_LOGS (its
    words before 'logs'), then ZELL_BYTE_BRAIN up to the word ending in
    kilix-npc-llm, then kilix-npc-llm on PATH."""
    environ = os.environ if environ is None else environ
    words = environ.get('ZELL_BYTE_LOGS', '').split()
    if words:
        return words[:words.index('logs')] if 'logs' in words else words
    words = environ.get('ZELL_BYTE_BRAIN', '').split()
    for index, word in enumerate(words):
        if word.endswith('kilix-npc-llm'):
            return words[:index + 1]
    return ['kilix-npc-llm']


def summary_models(run=None, environ=None):
    """[(title, id)] of the models that can summarize, or (None, reason)."""
    import json
    run = run or subprocess.run
    command = npc_command(environ)
    if not shutil.which(command[-1]) and not Path(command[-1]).is_file():
        return None, 'kilix-npc-llm is not installed, so the Librarian has no models to ask.'
    try:
        result = run([*command, 'logs', 'list'], capture_output=True, text=True, timeout=10, check=False)
        listed = json.loads(result.stdout).get('models', [])
    except (OSError, ValueError, AttributeError, subprocess.TimeoutExpired):
        return None, 'The model list came back garbled.'
    found = [(m['title'], m['id']) for m in listed if isinstance(m, dict)
             and isinstance(m.get('id'), str) and isinstance(m.get('title'), str)
             and m['id'] and not m['id'].startswith('-') and len(m['id']) < 96]
    return (found, None) if found else (None, 'No model is available to summarize with.')


def summarize(ui, path):
    """Ask for a model, then summarize the document in a new tab."""
    path = Path(path)
    if not path.is_file():
        ui.page_text('This file is unavailable. Reconnect its disk or add the new location.')
        return 'missing'
    found, reason = summary_models()
    if not found:
        ui.page_text(reason)
        return 'no-models'
    model = ui.choose(f'Summarize {path.stem[:40]} with', found)
    if not model:
        return None
    target = path
    if path.suffix.lower() not in TEXT | {PDF}:
        print(f'Preparing {path.name}...')
        target, reason = converted_pdf(ui.BASE, path)
        if not target:
            ui.page_text(reason)
            return 'unconverted'
    command = [*npc_command(), 'summarize-file', '--model', model, '--title', path.stem, '--', str(target)]
    return show_summary(ui, command, path.stem)


def tidy(output):
    """The summary without the 'Librarian: ...' progress lines, except the
    ones that say how it ended."""
    kept = [line for line in output.splitlines()
            if not line.startswith('Librarian: ') or any(word in line for word in ('failed', 'saved to', 'OCR', 'very long'))]
    return '\n'.join(kept).strip()


def show_summary(ui, command, title, popen=None):
    """Run the summary here in Zell's panel: progress lines appear as they
    come, then the summary is shown on its own scrollable page."""
    popen = popen or subprocess.Popen
    print(f'Summarizing {title}. This can take a few minutes for a long book.')
    try:
        process = popen(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                        text=True, errors='replace')
    except OSError as error:
        ui.page_text(f'Could not start the summary: {error}')
        return 'failed'
    output = []
    for line in process.stdout:
        output.append(line)
        if line.startswith('Librarian: '):
            print(line[len('Librarian: '):].rstrip())
    process.stdout.close()
    code = process.wait()
    text = ''.join(output)
    if code:
        ui.page_text(f'SUMMARY OF {title.upper()} FAILED\n\n' + (text.strip() or f'Exit status {code}.'))
        return 'failed'
    ui.page_text(f'SUMMARY OF {title.upper()}\n\n' + (tidy(text) or 'The summary came back empty.'))
    return 'summarized'


def document_menu(ui, library, value):
    """What can be done with one document, most likely first."""
    path = Path(value)
    page = saved_page(ui.BASE, path)
    suffix = path.suffix.lower()
    entries = []
    if suffix in TEXT:
        entries.append(('Read', 'open'))
        entries.append(('Read aloud', 'speak'))
    else:
        entries.append((f'Continue reading at page {page}' if page else 'Read in kilix-pdf', 'open'))
        if page:
            entries.append(('Read from the first page', 'start'))
    if suffix == PDF:
        entries.append(('Convert to Markdown (kilix-pdf converter)', 'markdown'))
        entries.append(('Make a searchable copy (OCR)', 'ocr'))
    entries.append(('Summarize with an LLM (choose the model)', 'summarize'))
    entries += [('Show location', 'where'), ('Remove from library (keep the file)', 'remove')]
    operation = ui.choose(describe(ui.BASE, path), entries)
    if operation in {'open', 'start'}:
        open_document(ui, path, from_start=operation == 'start')
    elif operation == 'summarize':
        summarize(ui, path)
    elif operation == 'speak':
        ui.library(4, path)
    elif operation == 'markdown':
        ui.run(['kilix', 'app', 'run', 'kilix-pdf-conversion', '--', str(path)])
    elif operation == 'ocr':
        ui.library(3, path)
    elif operation == 'where':
        ui.page_text(value + '\n\n' + ('Available on disk.' if path.is_file() else
                                       'Unavailable. Reconnect the disk or add the new path.')
                     + '\n\nRefresh can add this file again if it is inside a saved folder.')
    elif operation == 'remove':
        library.remove_file(value)
        library.forget(value)
    return operation


def recent(ui, library):
    """Recently read documents that still exist, newest first."""
    return [p for p in library.data.get('recent', []) if Path(p).is_file()]


def continue_reading(ui):
    library = ui.zell_library.Library(ui, 'documents')
    items = recent(ui, library)
    if not items:
        ui.page_text('Nothing read yet. Open a document from the library first, and the Librarian will keep '
                     'your place.')
        return None
    return open_document(ui, items[0])


def recently_read(ui):
    library = ui.zell_library.Library(ui, 'documents')
    items = recent(ui, library)
    if not items:
        ui.page_text('Nothing read yet.')
        return None
    value = ui.choose('Recently read', [(describe(ui.BASE, p), p) for p in items])
    return document_menu(ui, library, value) if value else None
