import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import desktop
import zell_library as local
import zell_reader

import package_runtime


class StartTests(unittest.TestCase):
    def test_zell_starts_the_desktop_at_the_entrance(self):
        # main() is not run by a unit test; it must start the desktop with
        # zell_desktop_start (test_desktop.c holds what that does), not
        # with zell_desktop_init alone, which leaves Kilix mid-cave.
        main = (Path(__file__).resolve().parents[1]/'src/main.c').read_text()
        self.assertEqual(main.count('zell_desktop_start(&scene);'), 1)
        self.assertNotIn('zell_desktop_init(', main)


class NeuronteWeightsTests(unittest.TestCase):
    def test_zell_takes_split_v9_and_the_bundles_beside_it(self):
        with tempfile.TemporaryDirectory() as directory:
            weights = Path(directory, 'weights')
            weights.mkdir()
            for name in ('neuronte-split-v9.nrt', 'neuronte-split-v4.nrt', 'neuronte-term-letters-v1.nrt',
                         'neuronte-term-letters-v1.list.txt', 'neuronte-term-blocks-v1.nrt',
                         'neuronte-term-blocks-v1.list.txt', 'neuronte-term-math-v1.nrt',
                         'neuronte-kilix-chrome-v1.nrt', 'neuronte-kilix-chrome-v1.list.txt',
                         'neuronte-kilix-chrome-v2.nrt', 'neuronte-kilix-chrome-v2.symbols.txt',
                         'neuronte-emoji-v1.nrt', 'neuronte-ui9-v2.nrt'):
                (weights/name).touch()
            # Only listed bundles, each with its list: not term-math (no list
            # here) nor kilix-chrome-v2 (two cells wide, so never listed).
            self.assertEqual(package_runtime.neuronte_weights(Path(directory)),
                             ['neuronte-split-v9.nrt', 'neuronte-kilix-chrome-v1.nrt', 'neuronte-kilix-chrome-v1.list.txt',
                              'neuronte-term-blocks-v1.nrt', 'neuronte-term-blocks-v1.list.txt',
                              'neuronte-term-letters-v1.nrt', 'neuronte-term-letters-v1.list.txt'])
            # A checkout from before neuronte-v2 is refused, by name.
            (weights/'neuronte-split-v9.nrt').unlink()
            with self.assertRaises(SystemExit) as refused:
                package_runtime.neuronte_weights(Path(directory))
            self.assertIn('neuronte-v2', str(refused.exception))


class LibraryTests(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory();self.root=Path(self.tmp.name)
        self.state=patch.object(desktop,'BASE',self.root/'state');self.state.start()
    def tearDown(self):self.state.stop();self.tmp.cleanup()
    def test_open_libraries_preserve_edits_made_during_a_scan(self):
        books=self.root/'Books';books.mkdir()
        first=books/'one.txt';second=self.root/'two.txt'
        first.touch();second.touch()
        left=local.Library(desktop,'documents');right=local.Library(desktop,'documents')
        left.add(books,folder=True)
        right.add(second)
        self.assertCountEqual(right.data['files'],[str(first),str(second)])
        third=books/'three.txt';third.touch()
        def scan(path):
            right.remove('folders',str(books))
            return [str(first),str(third)],[]
        with patch.object(left,'scan',side_effect=scan):
            self.assertEqual(left.refresh(),(0,[]))
        left.remove_file(str(first))
        saved=local.Library(desktop,'documents')
        self.assertEqual(saved.data['files'],[str(second)])
        self.assertEqual(saved.data['folders'],[])

    def test_scan_filter_dedup_refresh_and_removal_preserve_originals(self):
        books=self.root/'Books';books.mkdir();(books/'one.epub').write_text('book')
        (books/'song.mp3').write_text('song');(books/'.hidden.pdf').touch()
        (books/'alias.pdf').symlink_to(books/'one.epub')
        lib=local.Library(desktop,'documents')
        self.assertEqual(lib.add(str(books),True),(1,[]))
        self.assertEqual(lib.add(str(books/'one.epub')),(0,[]))
        (books/'two.pdf').write_text('pdf');self.assertEqual(lib.refresh(),(1,[]))
        lib=local.Library(desktop,'documents');self.assertEqual(len(lib.data['files']),2)
        lib.remove_file(str(books/'one.epub'))
        self.assertTrue((books/'one.epub').is_file())
        (books/'two.pdf').unlink();self.assertIn(str(books/'two.pdf'),lib.data['files'])
    def test_limit_and_missing_folder_are_reported(self):
        folder=self.root/'Music';folder.mkdir()
        for i in range(3):(folder/f'{i}.flac').touch()
        lib=local.Library(desktop,'music')
        with patch.object(local,'LIMIT',2):
            count,errors=lib.add(str(folder),True);self.assertEqual(count,2);self.assertTrue(errors)
        with self.assertRaises(ValueError):lib.add(str(self.root/'missing'),True)
    def test_launcher_selects_neuronte_and_preserves_arguments(self):
        app=self.root/'installed';(app/'weights').mkdir(parents=True)
        (app/'weights/neuronte-split-v9.nrt').touch()
        binary=app/'zell-neuronte';binary.write_text('#!/bin/sh\nprintf "%s\\n" "$ZELL_NEURONTE_WEIGHTS" "$@"\n');binary.chmod(0o755)
        launcher=Path(__file__).resolve().parents[1]/'bin/zell'
        env=dict(os.environ,ZELL_NEURONTE_HOME=str(app));env.pop('ZELL_NEURONTE_WEIGHTS',None)
        result=subprocess.run([str(launcher),'argument with spaces','--version'],capture_output=True,text=True,env=env,check=True)
        self.assertEqual(result.stdout.splitlines(),[str(app/'weights/neuronte-split-v9.nrt'),'argument with spaces','--version'])
    def test_launcher_does_not_fall_back_to_legacy_zell(self):
        legacy=self.root/'legacy';legacy.mkdir()
        (legacy/'zell').write_text('#!/bin/sh\necho legacy\n');(legacy/'zell').chmod(0o755)
        app=self.root/'kilix-apps/kilix-zell';app.mkdir(parents=True)
        (app/'zell-neuronte').write_text('#!/bin/sh\necho neuronte\n');(app/'zell-neuronte').chmod(0o755)
        env=dict(os.environ,ZELL_NEURONTE_HOME=str(legacy),GPU_TERMINAL_HOME=str(self.root/'runtime'),GPU_TERMINAL_SOURCE_HOME=str(self.root))
        result=subprocess.run([str(Path(__file__).resolve().parents[1]/'bin/zell')],capture_output=True,text=True,env=env)
        self.assertEqual(result.returncode,0)
        self.assertEqual(result.stdout.strip(),'neuronte')


class FakeUI:
    """Just enough of desktop for the reader: menus answer from a script."""
    def __init__(self, base, answers=()):
        self.BASE = Path(base)
        self.zell_library = local
        self.answers = list(answers)
        self.tabs, self.pages, self.menus, self.runs, self.opened = [], [], [], [], []

    def state_read(self, name, default):
        return desktop.json.loads((self.BASE/name).read_text()) if (self.BASE/name).exists() else default

    def state_write(self, name, value):
        self.BASE.mkdir(parents=True, exist_ok=True)
        (self.BASE/name).write_text(desktop.json.dumps(value))

    def choose(self, title, entries):
        self.menus.append((title, entries))
        return self.answers.pop(0) if self.answers else None

    def open_tab(self, argv, title=None):
        self.tabs.append((argv, title))

    def page_text(self, text):
        self.pages.append(text)

    def run(self, argv, pause=True):
        self.runs.append(argv)

    def open_file(self, path):
        self.opened.append(path)

    def library(self, action, path=None):
        self.runs.append(['library', action, str(path)])


class ReaderTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.viewer = self.root/'kilix-pdf-viewer'
        self.viewer.write_text('#!/bin/sh\n')
        self.viewer.chmod(0o700)
        self.env = patch.dict(os.environ, {'KILIX_PDF_VIEWER': str(self.viewer)})
        self.env.start()
        self.book = self.root/'docs/A_Book.pdf'
        self.book.parent.mkdir()
        self.book.write_bytes(b'%PDF-1.4')

    def tearDown(self):
        self.env.stop()
        self.tmp.cleanup()

    def test_pdf_opens_in_kilix_pdf_and_resumes(self):
        ui = FakeUI(self.root/'state')
        self.assertEqual(zell_reader.open_document(ui, self.book), 'opened')
        argv, title = ui.tabs[-1]
        page_file = Path(argv[argv.index('--save-page')+1])
        self.assertEqual((argv[0], argv[-2:], title), (str(self.viewer), ['--', str(self.book)], 'Library / A_Book'))
        self.assertNotIn('--page', argv)
        page_file.write_text('37\n')
        zell_reader.open_document(ui, self.book)
        self.assertEqual(ui.tabs[-1][0][1:3], ['--page', '37'])
        zell_reader.open_document(ui, self.book, from_start=True)
        self.assertNotIn('--page', ui.tabs[-1][0])
        self.assertEqual(zell_reader.describe(ui.BASE, self.book), 'A Book · PDF · page 37')

    def test_recent_and_continue(self):
        ui = FakeUI(self.root/'state')
        other = self.book.with_name('Other.pdf')
        other.write_bytes(b'%PDF')
        zell_reader.open_document(ui, self.book)
        zell_reader.open_document(ui, other)
        library = local.Library(ui, 'documents')
        self.assertEqual(library.data['recent'], [str(other), str(self.book)])
        self.assertIn(str(other), library.data['files'])
        zell_reader.continue_reading(ui)
        self.assertEqual(ui.tabs[-1][0][-1], str(other))
        other.unlink()
        self.assertEqual(zell_reader.recent(ui, local.Library(ui, 'documents')), [str(self.book)])

    def test_hub_offers_continue_reading_first(self):
        ui = FakeUI(self.root/'state')
        zell_reader.open_document(ui, self.book)
        ui.answers = [None]
        local.hub(ui, 'documents')
        self.assertEqual(ui.menus[-1][1][0], ('Continue reading: A Book · PDF', 'continue'))

    def test_document_menu_actions(self):
        ui = FakeUI(self.root/'state', ['markdown'])
        zell_reader.document_menu(ui, local.Library(ui, 'documents'), str(self.book))
        self.assertEqual(ui.runs[-1], ['kilix', 'app', 'run', 'kilix-pdf-conversion', '--', str(self.book)])
        self.assertEqual([v for _, v in ui.menus[-1][1]], ['open', 'markdown', 'ocr', 'summarize', 'where', 'remove'])
        zell_reader.reading_dir(ui.BASE).mkdir(parents=True, exist_ok=True)
        (zell_reader.reading_dir(ui.BASE)/(zell_reader.key(self.book)+'.page')).write_text('4')
        ui.answers = ['start']
        zell_reader.document_menu(ui, local.Library(ui, 'documents'), str(self.book))
        self.assertEqual(ui.menus[-1][1][0][0], 'Continue reading at page 4')
        self.assertNotIn('--page', ui.tabs[-1][0])

    def test_other_formats_convert_once_then_open(self):
        ui = FakeUI(self.root/'state')
        epub = self.book.with_name('Novel.epub')
        epub.write_bytes(b'PK')
        calls = []

        def run(argv, **kw):
            calls.append(argv)
            Path(argv[-1]).write_bytes(b'%PDF')
            return subprocess.CompletedProcess(argv, 0, '', '')
        which = lambda name: '/usr/bin/'+name if name == 'ebook-convert' else None
        with patch.object(zell_reader.shutil, 'which', which), patch.object(zell_reader.subprocess, 'run', run):
            self.assertEqual(zell_reader.open_document(ui, epub), 'opened')
            zell_reader.open_document(ui, epub)
        self.assertEqual(len(calls), 1)
        opened = Path(ui.tabs[-1][0][-1])
        self.assertEqual((opened.parent.name, opened.suffix), ('library-pdf', '.pdf'))
        # The page is kept against the original, not the cached PDF.
        self.assertIn(zell_reader.key(epub), ui.tabs[-1][0][ui.tabs[-1][0].index('--save-page')+1])

    def test_no_converter_offers_the_desktop_app(self):
        ui = FakeUI(self.root/'state', ['xdg'])
        doc = self.book.with_name('Report.docx')
        doc.write_bytes(b'PK')
        with patch.object(zell_reader.shutil, 'which', lambda name: None):
            self.assertEqual(zell_reader.open_document(ui, doc), 'unconverted')
        self.assertIn('No converter for Word files', ui.pages[-1])
        self.assertEqual(ui.runs[-1], ['xdg-open', str(doc)])

    def test_text_keeps_the_preview(self):
        ui = FakeUI(self.root/'state')
        note = self.book.with_name('notes.md')
        note.write_text('# hi')
        zell_reader.open_document(ui, note)
        self.assertEqual((ui.opened, ui.tabs), ([note], []))

    def test_viewer_lookup(self):
        self.assertEqual(zell_reader.viewer(lambda n: None, {'KILIX_PDF_VIEWER': str(self.viewer)}), ([str(self.viewer)], True))
        self.assertEqual(zell_reader.viewer(lambda n: '/bin/'+n if n == 'kilix-pdf-viewer' else None, {}),
                         (['/bin/kilix-pdf-viewer'], True))
        self.assertEqual(zell_reader.viewer(lambda n: '/bin/kilix' if n == 'kilix' else None, {}),
                         (['kilix', 'app', 'run', 'kilix-pdf', '--'], False))
        self.assertEqual(zell_reader.viewer(lambda n: None, {}), (None, False))

    def test_catalog_viewer_gets_no_page_options(self):
        ui = FakeUI(self.root/'state')
        with patch.object(zell_reader, 'viewer', lambda: (['kilix', 'app', 'run', 'kilix-pdf', '--'], False)):
            zell_reader.open_document(ui, self.book)
        self.assertEqual(ui.tabs[-1][0], ['kilix', 'app', 'run', 'kilix-pdf', '--', str(self.book)])

    def test_station_actions_match_the_menu(self):
        source = (Path(__file__).resolve().parents[1]/'src/desktop.c').read_text()
        row = next(line for line in source.splitlines() if line.lstrip().startswith('{"Continue reading"'))
        self.assertEqual(row.count('","')+1, len(desktop.LIBRARY_ACTIONS))

    def test_summarize_asks_for_a_model_then_opens_a_tab(self):
        listed = '{"sources":[],"models":[{"id":"ollama:qwen","title":"Qwen (local)"},{"id":"-x","title":"bad"}]}'
        calls = []

        def run(argv, **kw):
            calls.append(argv)
            return subprocess.CompletedProcess(argv, 0, listed, '')
        npc = self.root/'kilix-npc-llm'
        npc.write_text('#!/bin/sh\n')
        env = {'ZELL_BYTE_BRAIN': f'{npc} ambient byte.json'}
        ui = FakeUI(self.root/'state', ['summarize', 'ollama:qwen'])
        ui.summaries = []
        record = lambda u, command, title: ui.summaries.append(command)
        with patch.dict(os.environ, env), patch.object(zell_reader.subprocess, 'run', run), \
                patch.object(zell_reader, 'show_summary', record):
            zell_reader.document_menu(ui, local.Library(ui, 'documents'), str(self.book))
        self.assertEqual(calls, [[str(npc), 'logs', 'list']])
        self.assertEqual(ui.menus[-1][1], [('Qwen (local)', 'ollama:qwen')])
        self.assertEqual(ui.tabs, [])
        self.assertEqual(ui.summaries[-1], [str(npc), 'summarize-file', '--model', 'ollama:qwen',
                                            '--title', 'A_Book', '--', str(self.book)])

    def test_summary_shows_in_the_panel(self):
        script = self.root/'fake-summary'
        script.write_text('#!/bin/sh\necho "Librarian: reading Book..."\necho\necho "It is about wells."\n'
                          'echo "Librarian: done in 3 s."\necho "Librarian: saved to /x.md"\n')
        script.chmod(0o700)
        ui = FakeUI(self.root/'state')
        with patch('builtins.print') as shown:
            self.assertEqual(zell_reader.show_summary(ui, [str(script)], 'Book'), 'summarized')
        self.assertIn('reading Book...', [c.args[0] for c in shown.call_args_list])
        self.assertEqual(ui.pages[-1], 'SUMMARY OF BOOK\n\nIt is about wells.\nLibrarian: saved to /x.md')
        script.write_text('#!/bin/sh\necho "Librarian: the summary failed. boom"\nexit 1\n')
        with patch('builtins.print'):
            self.assertEqual(zell_reader.show_summary(ui, [str(script)], 'Book'), 'failed')
        self.assertIn('boom', ui.pages[-1])

    def test_summarize_without_models_explains(self):
        ui = FakeUI(self.root/'state')
        with patch.object(zell_reader, 'summary_models', lambda: (None, 'No model is available to summarize with.')):
            self.assertEqual(zell_reader.summarize(ui, self.book), 'no-models')
        self.assertEqual((ui.pages[-1], ui.tabs), ('No model is available to summarize with.', []))

    def test_npc_command(self):
        self.assertEqual(zell_reader.npc_command({'ZELL_BYTE_LOGS': '/a/kilix-npc-llm logs'}), ['/a/kilix-npc-llm'])
        self.assertEqual(zell_reader.npc_command({'ZELL_BYTE_BRAIN': 'python3 /b/kilix-npc-llm ambient x.json'}),
                         ['python3', '/b/kilix-npc-llm'])
        self.assertEqual(zell_reader.npc_command({}), ['kilix-npc-llm'])

if __name__=='__main__':unittest.main()
