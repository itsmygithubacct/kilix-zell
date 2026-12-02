import importlib.util
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import unittest
import unittest.mock
from unittest.mock import patch

spec=importlib.util.spec_from_file_location('desktop',Path(__file__).resolve().parents[1]/'tools/desktop.py')
d=importlib.util.module_from_spec(spec);spec.loader.exec_module(d)

class DesktopTests(unittest.TestCase):
    def test_package_names_cannot_inject_options_or_shell(self):
        for value in ['vim','libssl3:amd64','g++']:self.assertTrue(d.valid_package(value))
        for value in ['-y','vim; reboot','$(id)','a b','/tmp/package.deb','']:self.assertFalse(d.valid_package(value))
    def test_urls(self):
        self.assertTrue(d.valid_url('https://www.youtube.com/playlist?list=abc'))
        for url in ['file:///etc/passwd','--script=x','javascript:alert(1)','https://a:b@example.org']:
            self.assertFalse(d.valid_url(url))
    def test_follow_requires_a_playlist_identifier(self):
        self.assertTrue(d.valid_playlist_url('https://www.youtube.com/playlist?list=PL123'))
        self.assertFalse(d.valid_playlist_url('https://www.youtube.com/watch?v=abc'))
        self.assertFalse(d.valid_playlist_url('https://example.org/playlist?list=PL123'))
    def test_cleanup_ignores_new_files_and_symlinks(self):
        with tempfile.TemporaryDirectory() as root:
            root=Path(root);cache=root/'cache';cache.mkdir()
            old=cache/'old.png';old.write_text('old');os.utime(old,(1,1))
            fresh=cache/'new.png';fresh.write_text('new')
            external=root/'personal';external.write_text('important');os.utime(external,(1,1))
            (cache/'link').symlink_to(external)
            (cache/'directory').symlink_to(root,target_is_directory=True)
            self.assertEqual([r[0] for r in d.cleanup_candidates(cache)],[old])
            self.assertEqual(external.read_text(),'important')
    def test_cleanup_requires_explicit_confirmation(self):
        with tempfile.TemporaryDirectory() as root:
            root=Path(root);cache=root/'.cache/thumbnails';cache.mkdir(parents=True)
            file=cache/'old';file.write_text('keep');os.utime(file,(1,1))
            with patch.object(d.Path,'home',return_value=root),patch('builtins.input',return_value='no'):
                d.housekeeping(3)
            self.assertTrue(file.exists())
    def test_state_is_atomic_private_and_model_schema_is_compatible(self):
        with tempfile.TemporaryDirectory() as root,patch.object(d,'BASE',Path(root)):
            with patch.object(d,'choose',return_value='qwen3.5-4b'),patch.object(d,'run'),patch('builtins.input',return_value='Vulkan1'):
                d.admin(5)
            saved=d.state_read('model.json',{})
            self.assertEqual(saved,{'schema':'kilix.zell.model/v1','model':'qwen3.5-4b','device':'Vulkan1'})
            self.assertEqual((Path(root)/'model.json').stat().st_mode&0o777,0o600)
    def test_shell_and_tui_are_separate_commands(self):
        with patch.object(d,'run') as run:
            d.desktop(6,0);run.assert_called_with(['kilix-tui'],pause=False)
            d.desktop(7,0);run.assert_called_with(['kilix','shell'],pause=False)
    def test_missing_command_does_not_spawn(self):
        with patch.object(d.shutil,'which',return_value=None),patch.object(d.subprocess,'run') as run:
            self.assertEqual(d.run(['missing-tool']),127);run.assert_not_called()
    def test_theater_install_uses_the_fixed_action(self):
        deb='google-chrome-stable_current_amd64.deb'
        self.assertTrue(d.theater_install_action_ok('firefox-esr','install-firefox-esr',None))
        self.assertTrue(d.theater_install_action_ok('chromium','install-chromium',''))
        self.assertTrue(d.theater_install_action_ok('chrome','install-chrome-deb',deb))
        self.assertFalse(d.theater_install_action_ok('chrome','install-chrome-deb','google-chrome-stable'))
        self.assertFalse(d.theater_install_action_ok('firefox-esr','install-firefox-esr',deb))
        self.assertFalse(d.theater_install_action_ok('chrome','install-firefox-esr',deb))
        firefox=d.theater_install_command({'browser':'firefox-esr','action':'install-firefox-esr','title':'Theater install'})
        self.assertEqual(firefox[0],sys.executable)
        self.assertTrue(firefox[1].endswith('zell_theater_install.py'))
        self.assertEqual(firefox[2],'install-firefox-esr')
        self.assertEqual(len(firefox),3)
        chrome=d.theater_install_command({'browser':'chrome','action':'install-chrome-deb','deb':deb})
        self.assertEqual(chrome[2],'install-chrome-deb')
        self.assertNotIn('sudo',chrome)
        self.assertNotIn('google-chrome-stable',chrome)
        self.assertIsNone(d.theater_install_command({'browser':'firefox-esr','action':'install-firefox-esr','argv':['sudo','apt-get']}))
        self.assertIsNone(d.theater_install_command({'argv':['apt-get','install','-y',deb]}))

    def test_local_helper_install_listing_and_keys(self):
        tools=Path(__file__).resolve().parents[1]/'tools'
        for name in ('zell_theater.py','zell_theater_browser.py','zell_theater_install.py'):
            self.assertTrue((tools/name).is_file(),name)
        if str(tools) not in sys.path:sys.path.insert(0,str(tools))
        import zell_theater as theater
        import zell_theater_browser as browser_mod
        import zell_theater_install as install
        runtime={'role':'installed','commit':'','selected':str(tools),'missing':''}

        class Missing:
            def which(self,name):
                return None

        def opened(browser):
            session=theater.TheaterSession(runtime,browser=Missing(),hold_audio=lambda *_args:False,play_frames=False)
            self.assertIsNone(session.handle({'cmd':'open','id':'u1','browser':browser,'source':{'kind':'url','url':'https://example.com/a'}}))
            events=[row for row in session.drain() if row.get('event')=='install']
            self.assertEqual(len(events),1)
            event=events[0]
            self.assertEqual(event['phase'],'request')
            self.assertNotIn('argv',event)
            self.assertTrue(d.theater_install_action_ok(event['browser'],event['action'],event.get('deb')))
            command=d.theater_install_command(event)
            self.assertEqual(command[2],event['action'])
            self.assertTrue(command[1].endswith('zell_theater_install.py'))
            encoded=json.dumps(event)
            self.assertLessEqual(len(encoded.encode()),65536)
            self.assertNotIn('argv',encoded)
            return event

        firefox=opened('firefox-esr')
        self.assertEqual(firefox['action'],'install-firefox-esr')
        self.assertNotIn('deb',firefox)
        chrome=opened('chrome')
        self.assertEqual(chrome['action'],'install-chrome-deb')
        self.assertEqual(chrome['deb'],browser_mod.CHROME_DEB_NAME)
        self.assertEqual(chrome['deb'],'google-chrome-stable_current_amd64.deb')
        chromium=opened('chromium')
        self.assertEqual(chromium['action'],'install-chromium')
        self.assertNotIn('deb',chromium)

        class Present:
            def which(self,name):
                return '/usr/bin/'+name
            def run(self,argv):
                raise AssertionError(argv)
            def confirm(self):
                raise AssertionError('confirm')
            def cleanup(self,path):
                return None
        self.assertEqual(install.main(['zell_theater_install.py','install-firefox-esr'],Present()),0)
        self.assertEqual(install.main(['zell_theater_install.py','sudo'],Present()),2)
        self.assertEqual(install.main(['zell_theater_install.py','install-firefox-esr','extra'],Present()),2)

        with tempfile.TemporaryDirectory() as root:
            root=Path(root)
            leaf=root
            while len(str(leaf))<560:
                leaf=leaf/('n'*40)
            leaf.mkdir(parents=True)
            video=leaf/'café.mp4'
            video.write_bytes(b'')
            self.assertGreater(len(str(video)),512)
            session=theater.TheaterSession(runtime,browser=Missing(),hold_audio=lambda *_args:False,play_frames=False)
            listed=session.handle({'cmd':'open','id':'fold1','browser':None,'source':{'kind':'folder','path':str(leaf)}})
            self.assertEqual(listed['event'],'listing')
            self.assertEqual(listed['entries'][0]['name'],'café.mp4')
            self.assertGreater(len(listed['entries'][0]['path']),512)
            self.assertIn('café',listed['entries'][0]['path'])
            self.assertLessEqual(len(json.dumps(listed).encode()),65536)
            self.assertEqual(session.items,{})
            first=root/'a.mp4'
            second=root/'b.mp4'
            first.write_bytes(b'')
            second.write_bytes(b'')
            # Empty stand-ins are not videos. Give them metadata so this
            # protocol check can open one. Non-empty invalid bytes stay rejected.
            original_probe=theater.probe_file
            def probe(path):
                info=original_probe(path)
                try:
                    empty=Path(path).is_file() and Path(path).stat().st_size==0
                except OSError:
                    empty=False
                if empty and not theater._playable(info):
                    return {'width':32,'height':32,'duration_ms':1000,'audio':False,'rate':12.0}
                return info
            theater.probe_file=probe
            try:
                opened_file=session.handle({'cmd':'open','id':'a','browser':None,'source':{'kind':'file','path':str(first)}})
                self.assertEqual(opened_file['id'],'a')
                self.assertEqual(opened_file['state'],'paused')
                session.active='a'
                session.items['a']['paused']=False
                session.items['a']['src_w']=32
                session.items['a']['src_h']=32
                other=session.handle({'cmd':'open','id':'b','browser':None,'source':{'kind':'file','path':str(second)}})
                self.assertEqual(other['id'],'b')
                self.assertEqual(other['state'],'paused')
                self.assertEqual(session.active,'a')
            finally:
                theater.probe_file=original_probe

        class Page:
            def __init__(self):
                self.keys=[]
            def which(self,name):
                return '/bin/true'
            def launch(self,browser,url,width,height):
                self.browser=browser
                self.url=url
            def key(self,key,modifiers=0,text=''):
                self.keys.append((key,modifiers,text))
                return True
            def close(self):
                return None
        page=Page()
        keyed=theater.TheaterSession(runtime,browser=page,hold_audio=lambda *_args:False,play_frames=False)
        keyed.handle({'cmd':'open','id':'u1','browser':'firefox-esr','source':{'kind':'url','url':'https://example.com/a'}})
        keyed.handle({'cmd':'use','id':'u1'})
        self.assertEqual(keyed.active,'u1')
        before=len(page.keys)
        keyed.handle({'cmd':'key','action':'up','key':'Enter','modifiers':0,'text':''})
        self.assertEqual(len(page.keys),before)
        keyed.handle({'cmd':'key','action':'down','key':'Enter','modifiers':0,'text':''})
        self.assertEqual(page.keys[-1][0],'Enter')

        class Inj:
            def __init__(self):
                self.chords=[]
            def chord(self,key,modifiers,action):
                self.chords.append((key,modifiers,action))
                return True
        class Sess:
            def __init__(self):
                self.inj=Inj()
            def make_injector(self):
                return self.inj
        real=browser_mod.PrivateBrowser(which=lambda name:None)
        real.session=Sess()
        self.assertTrue(real.key('Enter',0,''))
        self.assertEqual([row[2] for row in real.session.inj.chords],[1,3])


class BonsaiComputer(unittest.TestCase):
    """The Meditation room's desk computer opens Bonsai Image Generation."""
    def setUp(self):
        temporary=tempfile.TemporaryDirectory();self.addCleanup(temporary.cleanup)
        self.home=Path(temporary.name)
        # Nothing on PATH and a private home: only what a test installs is found.
        env=patch.dict(os.environ,{'HOME':str(self.home),'KILIX_BONSAI_PREFIX':str(self.home/'prefix'),
                                   'PATH':str(self.home/'empty')})
        env.start();self.addCleanup(env.stop)
    def install(self):
        binary=self.home/'prefix/bin/kilix-bonsai-image'
        binary.parent.mkdir(parents=True,exist_ok=True);binary.write_text('#!/bin/sh\n');binary.chmod(0o755)
        return binary
    def test_opens_the_installed_composer_in_one_tab(self):
        binary=self.install()
        with patch.object(d.subprocess,'run') as run,patch.object(d,'open_tab',return_value=0) as tab:
            self.assertEqual(d.desktop(62,0),0)
        run.assert_not_called()
        tab.assert_called_once_with([str(binary)],title='Bonsai Image')
    def test_installs_the_programs_first_when_missing(self):
        calls=[]
        def run(argv,**options):
            calls.append((argv,options));self.install()
            return subprocess.CompletedProcess(argv,0,'installed','')
        with patch.object(d.subprocess,'run',side_effect=run),patch.object(d,'open_tab',return_value=0) as tab:
            self.assertEqual(d.desktop(62,0),0)
        self.assertEqual([argv for argv,_ in calls],[['kilix','bonsai','--install-only']])
        # Installer output must not reach the station's dialogue stream.
        self.assertTrue(calls[0][1].get('capture_output'))
        self.assertIs(calls[0][1].get('stdin'),subprocess.DEVNULL)
        tab.assert_called_once_with([str(self.home/'prefix/bin/kilix-bonsai-image')],title='Bonsai Image')
    def test_install_failure_is_reported_without_a_tab(self):
        failed=subprocess.CompletedProcess([],1,'','no network')
        with patch.object(d.subprocess,'run',return_value=failed),patch.object(d,'open_tab') as tab, \
                patch('builtins.print') as shown:
            with self.assertRaises(SystemExit) as failure:d.desktop(62,0)
        self.assertEqual(failure.exception.code,1)
        tab.assert_not_called()
        self.assertIn('no network',' '.join(str(c.args[0]) for c in shown.call_args_list))
    def test_an_install_without_the_composer_opens_nothing(self):
        done=subprocess.CompletedProcess([],0,'','')
        with patch.object(d.subprocess,'run',return_value=done),patch.object(d,'open_tab') as tab, \
                patch('builtins.print'):
            with self.assertRaises(SystemExit) as failure:d.desktop(62,0)
        self.assertEqual(failure.exception.code,1)
        tab.assert_not_called()
    def test_tab_failure_exits_nonzero(self):
        self.install()
        with patch.object(d,'open_tab',return_value=1),patch('builtins.print'):
            with self.assertRaises(SystemExit) as failure:d.desktop(62,0)
        self.assertEqual(failure.exception.code,1)

class OpenTabEnvironment(unittest.TestCase):
    """A new Kilix tab does not inherit Zell's environment, so the renderer
    paths zell-neuronte resolved must travel with the command."""
    def test_renderer_paths_reach_the_new_tab(self):
        done=subprocess.CompletedProcess([],0,'','')
        env={'ZELL_NEURONTE_WEIGHTS':'/n/weights/neuronte-split-v9.nrt','ZELL_NEURONTE_LIBRARY':'/n/build/lib so',
             'UNRELATED':'x'}
        with patch.dict(os.environ,env),patch.object(d.subprocess,'run',return_value=done) as run,patch('builtins.print'):
            self.assertEqual(d.open_tab(['/bin/true'],title='T'),0)
        command=run.call_args.args[0]
        tail=command[command.index('--')+1:]
        self.assertEqual(tail[0],'env')
        self.assertIn('ZELL_NEURONTE_WEIGHTS=/n/weights/neuronte-split-v9.nrt',tail)
        self.assertIn('ZELL_NEURONTE_LIBRARY=/n/build/lib so',tail)
        self.assertFalse(any(part.startswith('UNRELATED=') for part in tail))
    def test_no_paths_no_env_wrapper(self):
        done=subprocess.CompletedProcess([],0,'','')
        cleared={name:'' for name in d.TAB_ENVIRONMENT}
        with patch.dict(os.environ,cleared),patch.object(d.subprocess,'run',return_value=done) as run,patch('builtins.print'):
            d.open_tab(['/bin/true'])
        command=run.call_args.args[0]
        self.assertEqual(command[command.index('--')+1],sys.executable)

class Pinball(unittest.TestCase):
    """The Game Room's pinball machine runs a local Kilix Pinball build."""
    def setUp(self):
        temporary=tempfile.TemporaryDirectory();self.addCleanup(temporary.cleanup)
        self.root=Path(temporary.name)
        printing=patch('builtins.print');self.printed=printing.start();self.addCleanup(printing.stop)
        env=patch.dict(os.environ,{'HOME':str(self.root/'home'),'PATH':str(self.root/'path')});env.start();self.addCleanup(env.stop)
        os.environ.pop('ZELL_PINBALL',None)
        (self.root/'path').mkdir()
    def executable(self,path):
        path.parent.mkdir(parents=True,exist_ok=True);path.write_text('#!/bin/sh\n');path.chmod(0o755);return path
    def test_resolver_order(self):
        self.assertIsNone(d.pinball_binary())
        default=self.executable(self.root/'home/gpu_terminal/games/kilix-pinball/bin/kilix-pinball')
        self.assertEqual(d.pinball_binary(),str(default))
        on_path=self.executable(self.root/'path/kilix-pinball')
        self.assertEqual(d.pinball_binary(),str(on_path))
        chosen=self.executable(self.root/'elsewhere/pinball')
        os.environ['ZELL_PINBALL']=str(chosen)
        self.assertEqual(d.pinball_binary(),str(chosen))
        plain=self.root/'plain';plain.write_text('');os.environ['ZELL_PINBALL']=str(plain)
        self.assertEqual(d.pinball_binary(),str(on_path))
        on_path.unlink();self.assertEqual(d.pinball_binary(),str(default))
    def test_argv(self):
        repo=self.root/'kilix-pinball';(repo/'assets').mkdir(parents=True)
        built=self.executable(repo/'bin/kilix-pinball')
        self.assertEqual(d.pinball_argv(str(built)),
                         ['env',f'KILIX_PINBALL_DATA_DIR={repo.resolve()}',str(built),'--renderer=auto'])
        installed=self.executable(self.root/'usr/bin/kilix-pinball')
        self.assertEqual(d.pinball_argv(str(installed)),[str(installed),'--renderer=auto'])
    def test_station_opens_a_tab_or_explains(self):
        built=self.executable(self.root/'path/kilix-pinball')
        with patch.object(d,'open_tab',return_value=0) as tab:
            self.assertEqual(d.desktop(d.PINBALL_MACHINE,0),0)
        tab.assert_called_once_with([str(built),'--renderer=auto'],title='Kilix Pinball')
        built.unlink()
        with patch.object(d,'open_tab') as tab,self.assertRaises(SystemExit) as stop:
            d.desktop(d.PINBALL_MACHINE,0)
        self.assertEqual(stop.exception.code,1);tab.assert_not_called()
        said=' '.join(str(c.args[0]) for c in self.printed.call_args_list if c.args)
        self.assertIn('ZELL_PINBALL',said);self.assertIn('kilix-pinball',said)
        with patch.object(d,'open_tab',return_value=1),self.assertRaises(SystemExit) as stop:
            self.executable(self.root/'path/kilix-pinball');d.pinball()
        self.assertEqual(stop.exception.code,1)


class FishTank(unittest.TestCase):
    def test_tank_opens_kilix_fishtank_in_a_tab(self):
        """Kilix Fishtank draws with Kitty graphics, which the floating terminal
        does not show, so it opens in a Kilix tab after its setup."""
        calls=[]
        def run(argv,**kw):
            calls.append(argv);return subprocess.CompletedProcess(argv,0,'','')
        with patch('builtins.print'),patch.object(d.subprocess,'run',side_effect=run),\
             patch.object(d,'open_tab',return_value=0) as tab,patch.object(d.zell_terminal,'terminal_loop') as window:
            self.assertEqual(d.desktop(67,0),0)
        self.assertEqual(calls,[['kilix','games','play','kilix-fishtank','--setup-only']])
        tab.assert_called_once_with(['kilix','games','play','kilix-fishtank'],title='Kilix Fishtank')
        window.assert_not_called()


class CardTable(unittest.TestCase):
    def setUp(self):
        printing=patch('builtins.print');printing.start();self.addCleanup(printing.stop)
    def test_menu_lists_card_games_then_never_mind(self):
        """Solitaire runs in Zell's own window: setup first, then the pinned
        build booted in place, never a Kilix tab."""
        shown=[]
        def choose(title,entries):
            shown.append((title,entries));return entries[0][1]
        calls=[]
        def run(argv,**kw):
            calls.append(argv);return subprocess.CompletedProcess(argv,0,'','')
        with patch.object(d,'choose',side_effect=choose),patch.object(d.subprocess,'run',side_effect=run),\
             patch.object(d,'open_tab') as tab,patch.object(d.zell_terminal,'terminal_loop',return_value=0) as window:
            self.assertEqual(d.desktop(d.CARD_TABLE,0),0)
        self.assertEqual(shown,[('Card games',[('Kilix Solitaire','solitaire'),('Never mind',None)])])
        self.assertEqual(calls,[['kilix','games','play','solitaire','--setup-only']])
        tab.assert_not_called()
        self.assertEqual(window.call_count,1)
        self.assertIn('DIALOGUE',vars(window.call_args.args[0]))
        window.assert_called_once_with(window.call_args.args[0],['env','TERM=tmux-256color','kilix','games','play','solitaire'],
                                       title='Kilix Solitaire',window_title='Kilix Solitaire',game=True,
                                       unset_env=('KITTY_LISTEN_ON',))
    def test_window_exit_and_setup_failure(self):
        ok=subprocess.CompletedProcess([],0,'','')
        with patch.object(d.subprocess,'run',return_value=ok):
            # Closed by the room (None) or the game's own exit: back at the table.
            for status,want in ((None,0),(0,0),(3,3)):
                with patch.object(d.zell_terminal,'terminal_loop',return_value=status):
                    self.assertEqual(d.card_window('solitaire','Kilix Solitaire'),want)
        bad=subprocess.CompletedProcess([],1,'','no such game')
        with patch.object(d.subprocess,'run',return_value=bad),patch.object(d.zell_terminal,'terminal_loop') as window,\
             self.assertRaises(SystemExit) as stop:
            d.card_window('solitaire','Kilix Solitaire')
        self.assertEqual(stop.exception.code,1);window.assert_not_called()
    def test_a_game_without_the_flag_opens_a_tab(self):
        with patch.object(d,'CARD_GAMES',(('hearts','Hearts',False),('solitaire','Kilix Solitaire'))),\
             patch.object(d,'choose',side_effect=['hearts','solitaire']),patch.object(d,'kilix_game',return_value=0) as tab,\
             patch.object(d,'card_window',return_value=0) as window:
            self.assertEqual(d.card_table(),0);self.assertEqual(d.card_table(),0)
        tab.assert_called_once_with('hearts','Hearts')
        window.assert_called_once_with('solitaire','Kilix Solitaire')
    def test_more_games_and_never_mind(self):
        with patch.object(d,'CARD_GAMES',(('solitaire','Kilix Solitaire',True),('hearts','Hearts',True))),\
             patch.object(d,'choose',return_value='hearts'),patch.object(d,'card_window',return_value=0) as play:
            self.assertEqual(d.card_table(),0)
        play.assert_called_once_with('hearts','Hearts')
        with patch.object(d,'choose',return_value=None),patch.object(d,'kilix_game') as play:
            self.assertEqual(d.card_table(),0)
        play.assert_not_called()


class PropArt(unittest.TestCase):
    """Painted props are optional: a missing PNG compiles to the 1x1 marker."""
    def test_missing_prop_is_a_clear_marker(self):
        spec=importlib.util.spec_from_file_location('compile_desktop',Path(__file__).resolve().parents[1]/'tools/compile_desktop.py')
        with tempfile.TemporaryDirectory() as empty,patch.dict(os.environ,{'ZELL_PROP_ART_DIR':empty}):
            compiler=importlib.util.module_from_spec(spec);spec.loader.exec_module(compiler)
            marker=compiler.prop('card-table')
            self.assertEqual(marker.size,(1,1));self.assertEqual(marker.getpixel((0,0))[3],0)
            self.assertEqual(compiler.premultiplied_pixels(marker,None),((1,1),bytes(4)))
        self.assertEqual(compiler.PROPS[:4],('potted-plant','potted-plant-sway','card-table','fishtank'))
        self.assertEqual(compiler.PROPS[4:6],('fish/ocellaris-clownfish','fish/ocellaris-clownfish-b'))
        self.assertEqual(len(compiler.PROPS),16)
        self.assertEqual(dict(compiler.SHEETS)['props'],[120,120,112,128]+[10]*12)
    def test_fishtank_water_comes_from_its_json(self):
        spec=importlib.util.spec_from_file_location('compile_desktop',Path(__file__).resolve().parents[1]/'tools/compile_desktop.py')
        with tempfile.TemporaryDirectory() as folder,patch.dict(os.environ,{'ZELL_PROP_ART_DIR':folder}):
            compiler=importlib.util.module_from_spec(spec);spec.loader.exec_module(compiler)
            self.assertEqual(compiler.fishtank_water(),compiler.FISHTANK_WATER)
            (Path(folder)/'fishtank-water.json').write_text('{"x": 10, "y": 20, "w": 30, "h": 40}')
            self.assertEqual(compiler.fishtank_water(),{'x':10,'y':20,'w':30,'h':40})
            (Path(folder)/'fishtank-water.json').write_text('{"x": 300, "y": 20, "w": 30, "h": 40}')
            with self.assertRaises(ValueError):compiler.fishtank_water()

class PottedPlant(unittest.TestCase):
    def test_plant_opens_plant_grower(self):
        calls=[]
        def run(argv,**kw):
            calls.append(argv);return subprocess.CompletedProcess(argv,0,'','')
        with patch('builtins.print'),patch.object(d.subprocess,'run',side_effect=run),\
             patch.object(d,'open_tab',return_value=0) as tab:
            self.assertEqual(d.desktop(65,0),0)
        self.assertEqual(calls,[['kilix','games','play','pleb-plant-grower','--setup-only']])
        tab.assert_called_once_with(['kilix','games','play','pleb-plant-grower'],title='Plant Grower')

class Billiards(unittest.TestCase):
    """The Game Room's pool table runs a local Kilix Billiards build."""
    def setUp(self):
        temporary=tempfile.TemporaryDirectory();self.addCleanup(temporary.cleanup)
        self.root=Path(temporary.name)
        printing=patch('builtins.print');self.printed=printing.start();self.addCleanup(printing.stop)
        self.env=patch.dict(os.environ,{'HOME':str(self.root/'home'),'PATH':str(self.root/'path')});self.env.start();self.addCleanup(self.env.stop)
        os.environ.pop('ZELL_BILLIARDS',None)
        (self.root/'path').mkdir()
    def executable(self,path):
        path.parent.mkdir(parents=True,exist_ok=True);path.write_text('#!/bin/sh\n');path.chmod(0o755);return path
    def test_resolver_order(self):
        self.assertIsNone(d.billiards_binary())
        default=self.executable(self.root/'home/gpu_terminal/games/kilix-billiards/bin/kilix-billiards')
        self.assertEqual(d.billiards_binary(),str(default))
        on_path=self.executable(self.root/'path/kilix-billiards')
        self.assertEqual(d.billiards_binary(),str(on_path))
        chosen=self.executable(self.root/'elsewhere/billiards')
        os.environ['ZELL_BILLIARDS']=str(chosen)
        self.assertEqual(d.billiards_binary(),str(chosen))
        # A setting that is not an executable falls through to the next.
        plain=self.root/'plain';plain.write_text('');os.environ['ZELL_BILLIARDS']=str(plain)
        self.assertEqual(d.billiards_binary(),str(on_path))
        os.environ['ZELL_BILLIARDS']=str(self.root/'missing')
        on_path.unlink();self.assertEqual(d.billiards_binary(),str(default))
    def test_argv(self):
        repo=self.root/'kilix-billiards';(repo/'content').mkdir(parents=True)
        built=self.executable(repo/'bin/kilix-billiards')
        self.assertEqual(d.billiards_argv(str(built)),
                         ['env',f'KILIX_BILLIARDS_DATA_DIR={repo.resolve()}',str(built),'--match','--renderer=auto'])
        installed=self.executable(self.root/'usr/bin/kilix-billiards')
        self.assertEqual(d.billiards_argv(str(installed)),[str(installed),'--match','--renderer=auto'])
    def test_station_opens_a_tab_or_explains(self):
        built=self.executable(self.root/'path/kilix-billiards')
        with patch.object(d,'open_tab',return_value=0) as tab:
            self.assertEqual(d.desktop(d.POOL_TABLE,0),0)
        tab.assert_called_once_with([str(built),'--match','--renderer=auto'],title='Kilix Billiards')
        built.unlink()
        with patch.object(d,'open_tab') as tab,self.assertRaises(SystemExit) as stop:
            d.desktop(d.POOL_TABLE,0)
        self.assertEqual(stop.exception.code,1);tab.assert_not_called()
        said=' '.join(str(c.args[0]) for c in self.printed.call_args_list if c.args)
        self.assertIn('ZELL_BILLIARDS',said)

class ArcadeSetup(unittest.TestCase):
    """The Game Room's wall screen chooses each cabinet's game."""
    LIST=('settings_file=/x/games.ini\nterminal-lander=on\tTerminal Lander\nbashed-earth=on\tBashed Earth\n'
          'kilix-pong=on\tPong\nchess-bash=off\tChess Bash\nBad Id=on\tNope\nweird=on\t\x01bad\n')
    def setUp(self):
        temporary=tempfile.TemporaryDirectory();self.addCleanup(temporary.cleanup)
        self.base=Path(temporary.name)
        base=patch.object(d,'BASE',self.base);base.start();self.addCleanup(base.stop)
        listing=subprocess.CompletedProcess([],0,self.LIST,'')
        self.listed=patch.object(d.subprocess,'run',return_value=listing)
        self.run=self.listed.start();self.addCleanup(self.listed.stop)
        printing=patch('builtins.print');printing.start();self.addCleanup(printing.stop)
    def menu(self,*answers):
        """choose() answering by label prefix; records each menu it was shown."""
        shown=[];answers=list(answers)
        def choose(title,entries):
            shown.append((title,[label for label,_ in entries]))
            if not answers:return None
            want=answers.pop(0)
            for label,value in entries:
                if label.strip().lstrip('* ').startswith(want):return value
            raise AssertionError(f'{want!r} not in {entries!r}')
        return patch.object(d,'choose',side_effect=choose),shown
    def test_defaults_without_config(self):
        self.assertEqual(d.arcade_config(),d.ARCADE_DEFAULTS)
        chooser,shown=self.menu()
        with chooser:self.assertEqual(d.desktop(d.ARCADE_SETUP,0),0)
        self.assertEqual(shown[0],('Arcade setup',['Left cabinet: Terminal Lander','Middle cabinet: PuzzLLM',
                                                   'Right cabinet: Bashed Earth','Restore the default games']))
    def test_catalog_lists_games_that_are_on_plus_puzzllm(self):
        self.assertEqual(d.arcade_catalog(),[('terminal-lander','Terminal Lander'),('bashed-earth','Bashed Earth'),
                                             ('kilix-pong','Pong'),('puzzllm','PuzzLLM')])
        self.assertEqual(self.run.call_args.args[0],['kilix','games','list'])
    def test_pick_a_game_saves_and_marks_current(self):
        chooser,shown=self.menu('Left cabinet','Pong')
        with chooser:d.desktop(d.ARCADE_SETUP,0)
        self.assertEqual(shown[1][0],'Left cabinet game')
        self.assertIn('* Terminal Lander (current)',shown[1][1])
        self.assertIn('  PuzzLLM',shown[1][1])
        self.assertNotIn('  Chess Bash',shown[1][1])
        self.assertEqual(shown[2][1][0],'Left cabinet: Pong')
        saved=d.state_read('arcade-cabinets.json',{})
        self.assertEqual({k:saved[k] for k in ('left','middle','right')},
                         {'left':'kilix-pong','middle':'puzzllm','right':'bashed-earth'})
        self.assertEqual((self.base/'arcade-cabinets.txt').read_text(),
                         'left\tkilix-pong\tPong\nmiddle\tpuzzllm\tPuzzLLM\nright\tbashed-earth\tBashed Earth\n')
    def test_restore_defaults(self):
        chooser,_=self.menu('Right cabinet','PuzzLLM','Restore')
        with chooser:d.desktop(d.ARCADE_SETUP,0)
        self.assertFalse((self.base/'arcade-cabinets.json').exists())
        self.assertFalse((self.base/'arcade-cabinets.txt').exists())
        self.assertEqual(d.arcade_config(),d.ARCADE_DEFAULTS)
    def test_garbage_config_falls_back(self):
        d.state_write('arcade-cabinets.json',{'left':'Bad Id','middle':'kilix-pong','right':'x','titles':{'x':'\x01'}})
        self.assertEqual(d.arcade_config(),d.ARCADE_DEFAULTS)
        d.state_write('arcade-cabinets.json',['nope'])
        self.assertEqual(d.arcade_config(),d.ARCADE_DEFAULTS)
    def test_cabinets_launch_the_configured_game(self):
        d.arcade_save({'left':('puzzllm','PuzzLLM'),'middle':('chess-bash','Chess Bash'),'right':('terminal-lander','Terminal Lander')})
        with patch.object(d,'kilix_game',return_value=0) as game,patch.object(d,'puzzllm',return_value=0) as puzzle:
            d.desktop(d.ARCADE_CABINETS['middle'],0);game.assert_called_with('chess-bash','Chess Bash')
            d.desktop(d.ARCADE_CABINETS['right'],0);game.assert_called_with('terminal-lander','Terminal Lander')
            d.desktop(d.ARCADE_CABINETS['left'],0);puzzle.assert_called_once_with()
            d.desktop(57,0);self.assertEqual(puzzle.call_count,2)
    def test_cabinets_default_games(self):
        with patch.object(d,'kilix_game',return_value=0) as game,patch.object(d,'puzzllm',return_value=0) as puzzle:
            d.desktop(60,0);game.assert_called_with('terminal-lander','Terminal Lander')
            d.desktop(61,0);game.assert_called_with('bashed-earth','Bashed Earth')
            d.desktop(59,0);puzzle.assert_called_once_with()
            d.desktop(58,0);game.assert_called_with('chess-bash','Chess Bash')
    def test_launcher_hook(self):
        d.arcade_save({**d.ARCADE_DEFAULTS,'right':('kilix-pong','Pong')})
        hook=unittest.mock.Mock(return_value=0)
        with patch.dict(d.ARCADE_LAUNCHERS,{'kilix-pong':hook}),patch.object(d,'kilix_game') as game:
            self.assertEqual(d.desktop(61,0),0)
        hook.assert_called_once_with('right','Pong');game.assert_not_called()

class D3Pong(unittest.TestCase):
    """d3's Kilix Pong: the binary, the tab, the result, the cabinet hook."""
    def setUp(self):
        temporary=tempfile.TemporaryDirectory();self.addCleanup(temporary.cleanup)
        self.root=Path(temporary.name);self.base=self.root/'state'
        base=patch.object(d,'BASE',self.base);base.start();self.addCleanup(base.stop)
        printing=patch('builtins.print');printing.start();self.addCleanup(printing.stop)
    def program(self,name,text='#!/bin/sh\n'):
        path=self.root/'bin'/name;path.parent.mkdir(exist_ok=True)
        path.write_text(text);path.chmod(0o755);return path
    def test_binary_discovery(self):
        pinned=self.program('kilix-pong')
        self.assertIsNone(d.pong_binary({'PATH':str(self.root/'none')}))
        built=self.program('pong-d3')
        self.assertEqual(d.pong_binary({'ZELL_PONG':str(built),'PATH':str(pinned.parent)}),str(built))
        self.assertIsNone(d.pong_binary({'ZELL_PONG':str(self.root/'missing'),'PATH':str(pinned.parent)}))
        old=subprocess.CompletedProcess([],0,'usage: kilix-pong --left C --right C\n','')
        new=subprocess.CompletedProcess([],0,'  --d3-model M --d3-url U\n','')
        self.assertIsNone(d.pong_binary({'PATH':str(pinned.parent)},run=lambda *a,**k:old))
        calls=[]
        def run(argv,**options):calls.append(argv);return new
        self.assertEqual(d.pong_binary({'PATH':str(pinned.parent)},run=run),str(pinned))
        self.assertEqual(calls,[[str(pinned),'--help']])
    def test_tab_argv(self):
        self.assertEqual(d.pong_argv('/p/kilix-pong','d3:2b','/s/r.json'),
                         ['/p/kilix-pong','--left','human','--right','d3','--d3-model','d3:2b','--result-file','/s/r.json'])
        with patch.object(d,'pong_binary',return_value='/p/kilix-pong'),patch.object(d,'open_tab',return_value=0) as tab:
            self.assertEqual(d.d3_pong('d3:4b'),0)
        argv=tab.call_args.args[0]
        self.assertEqual(tab.call_args.kwargs['title'],'Kilix Pong vs d3')
        self.assertEqual(argv[:4],[sys.executable,str(Path(d.__file__).resolve()),'--d3-match','/p/kilix-pong'])
        self.assertEqual(argv[4],'d3:4b')
        self.assertRegex(argv[5],r'/state/pong-result-\d+\.json$')
        with patch.object(d,'pong_binary',return_value=None),patch.object(d,'open_tab') as tab:
            self.assertEqual(d.d3_pong('d3:2b'),d.PONG_NEEDS_BUILD)
        tab.assert_not_called()
        self.assertEqual(d.d3_pong('d3:70b'),1)
        self.assertEqual([m for m,_ in d.PONG_MODELS],['d3:2b','d3:4b','d3:9b','d3:27b','needle2','needle3','lfm2','qwen'])
        self.assertEqual(d.pong_argv('/p/kilix-pong','qwen','/s/r.json'),
                         ['/p/kilix-pong','--left','human','--right','qwen','--result-file','/s/r.json'])
        self.assertIn('recommended',d.PONG_MODELS[0][1]);self.assertIn('slow',d.PONG_MODELS[3][1])
    def result(self,value):
        path=self.base/'pong-result-42.json';self.base.mkdir(exist_ok=True)
        path.write_text(value if isinstance(value,str) else json.dumps(value));return path
    def test_result_is_recorded_from_d3s_side(self):
        npc=self.program('kilix-npc-llm')
        path=self.result({'left':3,'right':11,'winner':'right','left_controller':'human','right_controller':'d3','d3_model':'d3:2b'})
        done=subprocess.CompletedProcess([],0,'','')
        with patch.dict(os.environ,{'ZELL_D3_BRAIN':f'{npc} ambient d3.json','ZELL_BYTE_LOGS':''}):
            run=unittest.mock.Mock(return_value=done)
            self.assertEqual(d.d3_record(path,'d3:4b',run=run),('win',11,3,'d3:2b'))
        self.assertEqual(run.call_args.args[0],[str(npc),'scores','record','--character','d3','--game','pong',
                                                '--result','win','--score','11-3','--model','d3:2b'])
        self.assertEqual((self.base/'d3-last-match.txt').read_text(),'42\twin\t11-3\n')
        self.assertFalse(path.exists())
        path=self.result({'left':11,'right':7,'winner':'left','right_controller':'d3','d3_model':None})
        run=unittest.mock.Mock(return_value=done)
        self.assertEqual(d.d3_record(path,'d3:9b',run=run),('loss',7,11,None))
        self.assertEqual(run.call_args.args[0][-6:],['--result','loss','--score','7-11','--model','d3:9b'])
    def test_unfinished_or_bad_results(self):
        run=unittest.mock.Mock()
        path=self.result({'left':2,'right':1,'winner':None,'right_controller':'d3','d3_model':'d3:2b'})
        self.assertEqual(d.d3_record(path,'d3:2b',run=run),('quit',1,2,'d3:2b'))
        run.assert_not_called()
        self.assertEqual((self.base/'d3-last-match.txt').read_text(),'42\tquit\t1-2\n')
        for bad in ('not json',[],{'left':'3','right':1,'winner':'left','right_controller':'d3'},
                    {'left':3,'right':1,'winner':'up','right_controller':'d3'},
                    {'left':3,'right':1,'winner':'left','right_controller':'cpu'},
                    {'left':True,'right':1,'winner':'left','right_controller':'d3'}):
            self.assertIsNone(d.d3_record(self.result(bad),'d3:2b',run=run))
        self.assertIsNone(d.d3_record(self.root/'missing.json','d3:2b',run=run))
        run.assert_not_called()
    def test_match_runs_pong_then_records(self):
        result=self.base/'pong-result-7.json'
        def call(argv):
            self.assertEqual(argv,d.pong_argv('/p/pong','d3:2b',str(result)))
            self.base.mkdir(exist_ok=True)
            result.write_text(json.dumps({'left':5,'right':11,'winner':'right','right_controller':'d3','d3_model':'d3:2b'}))
            return 0
        with patch.object(d.subprocess,'call',side_effect=call),patch.object(d,'d3_npc_command',return_value=['npc']), \
                patch.object(d.subprocess,'run',return_value=subprocess.CompletedProcess([],0,'','')) as run:
            self.assertEqual(d.d3_match('/p/pong','d3:2b',str(result)),0)
        self.assertEqual(run.call_args.args[0][:3],['npc','scores','record'])
        self.assertEqual((self.base/'d3-last-match.txt').read_text(),'7\twin\t11-5\n')
    def test_npc_command(self):
        self.assertEqual(d.d3_npc_command({'ZELL_D3_BRAIN':'/x/kilix-npc-llm ambient d3.json'}),['/x/kilix-npc-llm'])
        self.assertEqual(d.d3_npc_command({'ZELL_BYTE_BRAIN':'/y/kilix-npc-llm ambient b.json'}),['/y/kilix-npc-llm'])
        self.assertEqual(d.d3_npc_command({}),['kilix-npc-llm'])
    def test_pong_cabinet_asks_and_uses_the_d3_path(self):
        self.assertIs(d.ARCADE_LAUNCHERS['kilix-pong'],d.arcade_pong)
        d.arcade_save({**d.ARCADE_DEFAULTS,'middle':('kilix-pong','Pong')})
        answers=['d3','d3:2b']
        menus=[]
        def choose(title,entries):menus.append((title,[l for l,_ in entries]));return answers.pop(0)
        with patch.object(d,'choose',side_effect=choose),patch.object(d,'d3_pong',return_value=0) as pong, \
                patch.object(d,'kilix_game') as game:
            self.assertEqual(d.desktop(59,0),0)
        pong.assert_called_once_with('d3:2b');game.assert_not_called()
        self.assertEqual(menus[0],('Pong',['Play against d3','Play the normal game']))
        self.assertEqual(menus[1][1][0],'d3:2b (quick, recommended)')
        answers[:]=['normal']
        with patch.object(d,'choose',side_effect=choose),patch.object(d,'d3_pong') as pong, \
                patch.object(d,'kilix_game',return_value=0) as game:
            d.desktop(59,0)
        game.assert_called_once_with('kilix-pong','Pong');pong.assert_not_called()
        answers[:]=['d3','d3:2b']
        with patch.object(d,'choose',side_effect=choose),patch.object(d,'d3_pong',return_value=3):
            with self.assertRaises(SystemExit) as stop:d.desktop(59,0)
        self.assertEqual(stop.exception.code,3)
    def test_d3_pong_command_line(self):
        script=Path(d.__file__).resolve()
        env={**os.environ,'KILIX_ZELL_STATE':str(self.base),'ZELL_PONG':str(self.root/'missing'),'PATH':os.environ.get('PATH','')}
        done=subprocess.run([sys.executable,str(script),'--d3-pong','d3:2b'],env=env,capture_output=True,text=True,timeout=60)
        self.assertEqual(done.returncode,3,done.stderr)
        self.assertIn('ZELL_PONG',done.stdout)
if __name__=='__main__':unittest.main()
