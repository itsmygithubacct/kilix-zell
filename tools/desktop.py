#!/usr/bin/env python3
"""Zell's interactive desktop services. Commands are argv lists, never shell text."""
from __future__ import annotations
import calendar
import configparser
import datetime
import json
import os
from pathlib import Path
import re
import signal
import shlex
import shutil
import subprocess
import sys
import tempfile
import time
from urllib.parse import parse_qs, urlparse
from types import SimpleNamespace
sys.path.insert(0, str(Path(__file__).resolve().parent))
import zell_media
import zell_library
import zell_reader
import zell_vitals
import zell_debug
import fcntl
import struct
import termios
import zell_rooms
import zell_terminal
import zell_projects
import zell_weather
import zell_os
import zell_audio
import zell_agents
from zell_dialogue import Dialogue
DIALOGUE = None

BASE = Path(os.environ.get('KILIX_ZELL_STATE', Path(os.environ.get('GPU_TERMINAL_HOME', Path.home()/'.local/gpu_terminal'))/'kilix-zell/state'))

def state_write(name, value):
    BASE.mkdir(parents=True, exist_ok=True, mode=0o700)
    fd, temporary = tempfile.mkstemp(prefix='.'+name, dir=BASE)
    try:
        with os.fdopen(fd,'w') as f:
            json.dump(value, f, indent=2); f.write('\n')
        os.replace(temporary, BASE/name)
    finally:
        if os.path.exists(temporary): os.unlink(temporary)

def state_read(name, default):
    try: return json.loads((BASE/name).read_text())
    except (OSError, ValueError): return default

# The renderer paths zell-neuronte resolved at start. A new Kilix tab does not
# inherit this process's environment, so without them the tab's Neuronte shell
# fell back to a default checkout that may not exist.
TAB_ENVIRONMENT=('KILIX_PDF_VIEWER','ZELL_NEURONTE_WEIGHTS','ZELL_NEURONTE_LIBRARY','KILIX_ZELL_NEURONTE_DISPLAY',
                 'NEURONTE_HOME','KILIX_ZELL_STATE','GPU_TERMINAL_HOME')

def tab_environment():
    return ['%s=%s'%(name,os.environ[name]) for name in TAB_ENVIRONMENT if os.environ.get(name)]

def open_tab(argv, title=None):
    carried=tab_environment()
    command=['kilix','new-tab','--title',title or 'Zell / '+Path(argv[0]).name,'--',
             *(['env',*carried] if carried else []),
             sys.executable,str(Path(__file__).resolve()),'--terminal',json.dumps(argv)]
    result=subprocess.run(command,capture_output=True,text=True,timeout=20)
    print('Opened in a Kilix tab. Return to the cave tab when ready.' if result.returncode==0
          else 'Could not open a Kilix tab: '+(result.stderr or result.stdout))
    return result.returncode


def fit_neuronte(argv, size=None):
    """Size a Neuronte display command to the tab it is about to fill.

    neuronte_display.py draws a fixed grid (80x25 unless told otherwise), which
    is a small picture in the corner of a full tab. Called inside the new tab,
    this asks the terminal for its pixel size and passes the grid that fits.
    """
    if len(argv)<2 or Path(argv[1]).name!='neuronte_display.py':return argv
    options=argv[2:argv.index('--')] if '--' in argv else argv[2:]
    if '--cols' in options or '--rows' in options:return argv
    if size is None:
        try:
            _,_,width,height=struct.unpack('HHHH',fcntl.ioctl(sys.stdout.fileno(),termios.TIOCGWINSZ,bytes(8)))
        except (OSError,ValueError):return argv
    else:width,height=size
    if width<=0 or height<=0:return argv  # the terminal did not report pixels
    # 8x16-pixel cells; the display accepts 20..240 columns and 18..120 rows.
    cols=max(20,min(240,width//8));rows=max(18,min(120,height//16))
    return [*argv[:2],'--cols',str(cols),'--rows',str(rows),*argv[2:]]


def run(argv, *, pause=True):
    if not shutil.which(argv[0]):
        print(f'{argv[0]} is not installed. Use Administrator to install the tool.'); return 127
    if DIALOGUE:
        interactive={'kilix-tui','top','htop','btop','alsamixer','nano','vim','vi','nvim','less','kilix-launcher'}
        external=(Path(argv[0]).name in interactive or argv[0]=='sudo' or
                  (argv[0]=='kilix' and len(argv)>1 and argv[1] in {'shell','settings','app'}))
        if external:return open_tab(argv)
        if Path(argv[0]).name in {'journalctl','systemctl'}:argv=[*argv,'--no-pager']
        print('Working...')
        process=subprocess.Popen(argv,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
        # Drain all output, keeping only a bounded preview in memory.
        preview='';truncated=False
        for line in iter(lambda:process.stdout.readline(4096),''):
            if len(preview)<5200:preview+=line[:5200-len(preview)]
            else:truncated=True
        process.stdout.close()
        result=process.wait()
        DIALOGUE.page(preview+('\n[Output truncated.]' if truncated else '')+f'\nExit status: {result}')
        return result
    process=subprocess.Popen(argv)
    try: result=process.wait()
    except KeyboardInterrupt:
        process.terminate()
        try: process.wait(timeout=2)
        except subprocess.TimeoutExpired:
            process.kill(); process.wait()
        result=130
    if result: print(f'Command exited with status {result}.')
    if pause: input('\nEnter to return to Zell... ')
    return result

def choose(title, entries):
    if DIALOGUE:return DIALOGUE.choose(title,entries)
    if not entries: print('Nothing found.'); return None
    query=''; page=0
    while True:
        rows=[e for e in entries if query.casefold() in str(e[0]).casefold()]
        print('\n'+title+'\n'+'─'*50)
        for i,(label,_) in enumerate(rows[page:page+18],page+1): print(f'{i:3}  {label}')
        print(f'{len(rows)} results. /text filter, n next, p previous, Enter back')
        answer=input('Choose: ').strip()
        if not answer:return None
        if answer.startswith('/'):query=answer[1:];page=0
        elif answer=='n':page=min(max(0,len(rows)-1)//18*18,page+18)
        elif answer=='p':page=max(0,page-18)
        elif answer.isdigit() and 0<int(answer)<=len(rows): return rows[int(answer)-1][1]

def page_text(text):
    if DIALOGUE:return DIALOGUE.page(text)
    if shutil.which('less'):
        subprocess.run(['less','-R'],input=text.encode(),check=False)
    else: print(text);input('\nEnter to continue... ')

def file_pick(root, suffixes=None):
    root=Path(root).expanduser()
    while True:
        try: children=sorted(root.iterdir(),key=lambda p:(not p.is_dir(),p.name.casefold()))
        except OSError as e: print(e);return None
        entries=[('../',root.parent)]
        entries += [(p.name+('/' if p.is_dir() else ''),p) for p in children if not p.name.startswith('.') and (p.is_dir() or suffixes is None or p.suffix.lower() in suffixes)]
        picked=choose(str(root),entries)
        if picked is None:return None
        if picked.is_dir(): root=picked
        else:return picked

def open_file(path):
    if path is None:return
    if path.suffix.lower() in {'.txt','.md','.json','.jsonl','.log','.csv','.py','.c','.h'}:
        if DIALOGUE:
            with path.open(errors='replace') as stream:preview=stream.read(5501)
            page_text(preview)
            if choose(path.name,[('Open full file in a Kilix tab','open')])=='open':open_tab(['less','-R','--',str(path)])
        else:run(['less','-R','--',str(path)])
    else:run(['xdg-open',str(path)])

def log_roots():
    home=Path.home()
    return [home/'.grok/sessions',home/'.codex/sessions',home/'.local/gpu_terminal/kilix/state/transcripts',home/'.local/state/kilix']

def log_files(roots):
    rows=[]
    for root in roots:
        if not root.exists():continue
        for directory, dirs, files in os.walk(root,followlinks=False):
            dirs[:]=[d for d in dirs if d not in {'node_modules','.git','compaction_checkpoints'} and not (Path(directory)/d).is_symlink()]
            for name in files:
                p=Path(directory)/name
                if p.is_symlink() or p.suffix not in {'.log','.jsonl','.txt'}:continue
                try:rows.append((p.stat().st_mtime,p))
                except OSError:pass
            if len(rows)>20000:break
    return [(str(p.relative_to(Path.home())),p) for _,p in sorted(rows,reverse=True)]

def logs(action):
    if action==6:return open_file(file_pick(Path('/var/log')))
    if action<3:
        options=[['--user','-n','200'],['--user','-u','*','-n','200'],['-b','-p','warning','-n','200']][action]
        if action==0:options=['-n','200']
        return run(['journalctl',*options])
    roots=log_roots()
    selected=choose('Recent logs (newest first)',log_files(roots[:2] if action==3 else roots[2:] if action==4 else roots))
    if not selected:return
    if action==5:
        needle=input('Literal search text: ').strip()
        if not needle:return
        found=[]
        with selected.open(errors='replace') as f:
            for number,line in enumerate(f,1):
                if needle.casefold() in line.casefold():found.append(f'{number}: {line[:2000]}')
                if len(found)>=500:found.append('Stopped at 500 matches.');break
        page_text(''.join(found) or 'No matches.')
    else:open_file(selected)

def valid_package(name):return bool(re.fullmatch(r'[a-z0-9][a-z0-9+.-]*(?::[a-z0-9]+)?',name))
def admin(action):
    if action==6:return zell_terminal.run_update(sys.modules[__name__])
    if action==7:return page_text(vitals_snapshot()['details'])
    if action==0:return run(['kilix','settings'])
    if action==1:
        packages=input('Debian package names (space separated): ').split()
        if not packages or not all(valid_package(p) for p in packages):print('Invalid package name.');return
        if run(['apt-get','--simulate','install',*packages],pause=False):return
        if input('Install the packages shown above? Type install: ')=='install':run(['sudo','apt-get','install',*packages])
    elif action==2:run(['dpkg-query','-W'])
    elif action==3:
        result=subprocess.run(['systemctl','--user','list-units','--type=service','--all','--no-legend','--plain'],capture_output=True,text=True)
        if result.returncode:print(result.stderr);return
        units=[(line.strip(),line.split()[0]) for line in result.stdout.splitlines() if line.split()]
        unit=choose('User services',units)
        if unit:
            operation=choose(unit,[(name,name) for name in ['status','start','restart','stop']])
            if operation and (operation=='status' or input(f'{operation} {unit}? Type yes: ')=='yes'):
                run(['systemctl','--user',operation,unit])
    elif action==4:run(['ip','-brief','address'])
    elif action==5:
        print('Current Zell settings:',state_read('model.json',{'model':'auto','device':'auto'}))
        model=choose('Model',[('Automatic (Ask first, 10 second larger-model limit)','auto'),('Qwen 3.5 0.8B no-loop','qwen-0.8b-no-loop-02'),('Qwen 3.5 4B','qwen3.5-4b')])
        if model is None:return
        run(['kilix-llm','devices'],pause=False)
        device=input('Device (auto or VulkanN; Enter=auto): ').strip() or 'auto'
        if not re.fullmatch(r'auto|Vulkan[0-9]+',device):print('Invalid device.');return
        state_write('model.json',{'schema':'kilix.zell.model/v1','model':model,'device':device});print('Saved. The next question uses this selection.')

def health():
    lines=[datetime.datetime.now().strftime('%Y-%m-%d %H:%M'),f'Load averages: {os.getloadavg()}']
    for root in ('/',str(Path.home())):
        total,used,free=shutil.disk_usage(root);lines.append(f'{root}: {free/2**30:.1f} GiB free / {total/2**30:.1f} GiB total')
    try:
        lines.extend(line.strip() for line in Path('/proc/meminfo').read_text().splitlines() if line.startswith(('MemTotal:','MemAvailable:','SwapFree:')))
        lines.append(f'Uptime: {float(Path("/proc/uptime").read_text().split()[0])/3600:.1f} hours')
    except OSError:pass
    if shutil.which('nvidia-smi'):
        p=subprocess.run(['nvidia-smi','--query-gpu=name,memory.used,power.draw,temperature.gpu','--format=csv'],capture_output=True,text=True);lines.append(p.stdout or p.stderr)
    page_text('\n'.join(lines))

def cleanup_candidates(root, now=None):
    now=time.time() if now is None else now
    if root.is_symlink() or not root.exists():return []
    results=[]
    for directory,dirs,files in os.walk(root,followlinks=False):
        dirs[:]=[d for d in dirs if not (Path(directory)/d).is_symlink()]
        for name in files:
            p=Path(directory)/name
            try:
                st=p.lstat()
                if p.is_file() and not p.is_symlink() and now-st.st_mtime>30*86400:results.append((p,st.st_size,st.st_mtime_ns))
            except OSError:pass
    return results

def housekeeping(action):
    if action==0:return health()
    if action==1:return run(['df','-h'])
    if action==2:return run(['du','-x','-h','--max-depth=1',str(Path.home())])
    if action==4:return run(['top'])
    if action==5:
        run(['du','-sh','/var/cache/apt/archives'],pause=False)
        print('apt-get clean removes downloaded package archives, not installed software.')
        if input('Clean the downloaded package cache? Type clean: ')=='clean':run(['sudo','apt-get','clean'])
        return
    root=Path.home()/'.cache/thumbnails'
    rows=cleanup_candidates(root)
    print(f'{len(rows)} thumbnails older than 30 days: {sum(r[1] for r in rows)/2**20:.2f} MiB')
    for p,size,_ in rows[:100]:print(f'{size:9} {p}')
    if len(rows)>100:print(f'...and {len(rows)-100} more files under {root}')
    if not rows or input('Permanently remove these cached thumbnails? Type clean: ')!='clean':return
    removed=0
    for p,size,stamp in rows:
        try:
            if root.is_symlink() or any(q.is_symlink() for q in p.parents if q!=Path('/')):continue
            st=p.lstat()
            if not p.is_symlink() and st.st_mtime_ns==stamp and st.st_size==size:p.unlink();removed+=1
        except OSError:pass
    print(f'Removed {removed} old cached thumbnails. Personal files were not selected.')

def valid_url(url):
    parsed=urlparse(url)
    return parsed.scheme in {'https','http'} and bool(parsed.hostname) and not parsed.username and not parsed.password

def valid_playlist_url(url):
    parsed=urlparse(url)
    return valid_url(url) and parsed.hostname in {'youtube.com','www.youtube.com','music.youtube.com','youtu.be'} and bool(parse_qs(parsed.query).get('list'))

def media_ui():
    return SimpleNamespace(BASE=BASE,state_read=state_read,state_write=state_write,
                           choose=choose,page_text=page_text,valid_url=valid_url)

def play(target):
    return zell_media.play(media_ui(),str(target))

def music(action):
    if action==9:return zell_media.find_in_browser(sys.modules[__name__])
    if action==8:return zell_audio.configure(sys.modules[__name__])
    if action==7:return zell_library.hub(sys.modules[__name__],'music')
    ui=media_ui()
    if action==0:return zell_media.amp(ui)
    if action==2:return zell_media.hub(ui)
    if action==3:return zell_media.hub(ui,add=True)
    if action==4:return run(['alsamixer'])
    if action==6:return zell_media.jobs(ui)
    if action==5:
        last=state_read('last-media.json',{})
        source=last.get('source','') if isinstance(last,dict) else ''
        target=input(f'Media path or URL (Enter uses {source or "last played"}): ').strip() or source
        if target:zell_media.start_transcript(ui,target)
        return
    target=input('Local media path or HTTP(S) URL: ').strip()
    if not valid_url(target):
        path=Path(target).expanduser()
        if not target or not path.is_file():print('Enter an existing file or an HTTP(S) URL.');return
        target=str(path.resolve())
    action=choose('Open media',[('Watch video','watch'),('Listen in Kilix Amp','listen'),
        ('Transcribe audio','transcribe'),('Watch and transcribe','watch_transcribe'),
        ('Listen and transcribe','listen_transcribe')])
    if not action:return
    if 'transcribe' in action:zell_media.start_transcript(ui,target)
    if action.startswith('watch') or action.startswith('listen'):
        zell_media.play(ui,target,listen=action.startswith('listen'))

def find_file():
    query=input('Filename contains: ').strip().casefold()
    if not query:return
    results=[]
    for directory,dirs,files in os.walk(Path.home(),followlinks=False):
        dirs[:]=[d for d in dirs if not d.startswith('.') and d not in {'node_modules','build','target'} and not (Path(directory)/d).is_symlink()]
        for name in files:
            if query in name.casefold():results.append((str(Path(directory)/name),Path(directory)/name))
        if len(results)>=1000:break
    picked=choose('Matching files (up to 1000)',results[:1000])
    if picked is None:return
    if picked.suffix.lower() in zell_library.KINDS['documents']:return zell_reader.open_document(sys.modules[__name__],picked)
    open_file(picked)

# The Librarian's actions, in the order desktop.c lists them.
LIBRARY_ACTIONS=('continue','library','recent','find','ocr-image','ocr-pdf','speak','convert','audiobook','help')

def library(action, path=None):
    ui=sys.modules[__name__]
    name=LIBRARY_ACTIONS[action] if isinstance(action,int) and 0<=action<len(LIBRARY_ACTIONS) else action
    if name=='continue':return zell_reader.continue_reading(ui)
    if name=='library':return zell_library.hub(ui,'documents')
    if name=='recent':return zell_reader.recently_read(ui)
    if name=='help':return zell_library.guide(ui,'documents')
    if name=='find':return find_file()
    if name=='convert':return run(['kilix','app','run','kilix-pdf-conversion'])
    action={'ocr-image':2,'ocr-pdf':3,'speak':4,'audiobook':6}.get(name,action)
    p=Path(path) if path else file_pick(Path.home())
    if not p:return
    if action==2:return run(['kilix','app','run','kilix-pdf-conversion','--','ocr',str(p)])
    if action==3:
        dest=p.with_name(p.stem+'-ocr.pdf')
        if dest.exists():print(f'{dest} already exists; choose a different input or rename the output.');return
        if input(f'Create searchable PDF {dest}? Type create: ')=='create':run(['ocrmypdf','--skip-text',str(p),str(dest)])
    if action in {4,6}:
        if p.suffix.lower() not in {'.txt','.md'}:print('Choose a text or Markdown file. Use OCR for scanned documents first.');return
        argv=['kilix-tts','--speak','-']
        if action==6:
            output=p.with_name(p.stem+'-audiobook.wav')
            if output.exists():print(f'{output} exists; refusing to overwrite it.');return
            if input(f'Create {output}? Type create: ')!='create':return
            argv+=['--output',str(output)]
        if not shutil.which('kilix-tts'):print('kilix-tts is not installed.');return
        with p.open('rb') as source:
            result=subprocess.run(argv,stdin=source,check=False,capture_output=bool(DIALOGUE))
        if result.returncode:print(f'Speech failed (status {result.returncode}).')

def notes(action):
    if action==3:
        from zell_journal import tasks
        return tasks(sys.modules[__name__])
    if action==4:
        from zell_journal import conversations
        return conversations(sys.modules[__name__])
    BASE.mkdir(parents=True,exist_ok=True,mode=0o700);path=BASE/'notebook.txt'
    if action==0:return page_text(path.read_text() if path.exists() else 'Your notebook is empty.')
    if action==1:
        text=input('Note: ').strip()
        if text:
            fd=os.open(path,os.O_WRONLY|os.O_CREAT|os.O_APPEND,0o600)
            with os.fdopen(fd,'a') as f:f.write(datetime.datetime.now().strftime('%Y-%m-%d %H:%M')+'  '+text+'\n')
    else:
        argv=[*shlex.split(os.environ.get('EDITOR','nano')),str(path)]
        open_tab(argv) if DIALOGUE else run(argv)

def applications():
    if shutil.which('kilix-launcher'):return run(['kilix-launcher'])
    roots=[Path(os.environ.get('XDG_DATA_HOME',Path.home()/'.local/share'))]
    roots += [Path(p) for p in os.environ.get('XDG_DATA_DIRS','/usr/local/share:/usr/share').split(':')]
    entries=[];seen=set()
    for root in roots:
        for path in sorted((root/'applications').glob('*.desktop')):
            if path.name in seen:continue
            seen.add(path.name)
            parser=configparser.ConfigParser(interpolation=None,strict=False)
            try:
                parser.read(path);entry=parser['Desktop Entry']
                if entry.get('Type')!='Application' or entry.get('Hidden','false')=='true' or entry.get('NoDisplay','false')=='true':continue
                if entry.get('TryExec') and not shutil.which(entry['TryExec']):continue
                if entry.get('Exec'):entries.append((entry.get('Name',path.stem),path))
            except (OSError,configparser.Error,KeyError):continue
    choice=choose('Applications',sorted(entries,key=lambda e:e[0].casefold()))
    if choice:run(['gio','launch',str(choice)])

def neuronte_shell():
    try:
        display=zell_terminal.load_display()
        if not (Path(display.__file__).parent/'build/libneuronte-display.so').is_file():
            raise RuntimeError('Neuronte presenter is missing.')
    except (RuntimeError, ImportError, OSError):
        return page_text('Neuronte terminal is unavailable. Install the complete Zell runtime payload.')
    shell=os.environ.get('SHELL') or '/bin/bash'
    if not Path(shell).is_file() or not os.access(shell,os.X_OK):shell='/bin/sh'
    print('Neuronte shell: Ctrl-A then q exits; Ctrl-A then n opens a terminal tab. '
          'Return to the cave tab to continue walking.')
    return open_tab([sys.executable,str(Path(__file__).with_name('zell_shell.py')),'--',shell,'-i'],title='Zell / Neuronte shell')


LAST_VITALS=None
def vitals_snapshot():
    ui=sys.modules[__name__]
    status=zell_vitals.snapshot(ui)
    from zell_system import restart_status
    restart=restart_status()
    status['restart_needed']=int(restart['needed'])
    status['details']+='\n\n'+restart['text']
    if restart['needed']:status['health']=min(status['health'] if status['health']>=0 else 100,85)
    watched=zell_projects.dirty_summary(ui)
    base=status['health'];count=watched['count']
    status['os_health']=base
    if count:status['health']=max(1,(base if base>=0 else 100)-count)
    status['dirty_files']=count if watched['known'] else -1
    global LAST_VITALS
    summary={k:status[k] for k in ('health','os_health','dirty_files','stamina','mana','age_days')}
    # Stamina moves every sample; log only when something else changed.
    if zell_debug.enabled() and {k:v for k,v in summary.items() if k!='stamina'}!=LAST_VITALS:
        LAST_VITALS={k:v for k,v in summary.items() if k!='stamina'};zell_debug.log('vitals',**summary)
    status['details']+=f"\n\nCombined health: {status['health']}%; Git penalty: {count} percentage points.\n"+watched['details']
    if base<0 and count:status['details']+='\nOS age unknown: only the known Git penalty is applied to 100%.'
    return status


# The Game Room's chess stool, by station. The arcade cabinets follow
# arcade-cabinets.json, set at the Arcade setup wall screen.
# The chess stool, and the Game Room's potted plant.
# The fish tank opens Kilix Fishtank in a Kilix tab: it draws with Kitty
# graphics, which Zell's floating terminal does not show.
KILIX_GAMES={58:('chess-bash','Chess Bash'),65:('pleb-plant-grower','Plant Grower'),67:('kilix-fishtank','Kilix Fishtank')}

ARCADE_SETUP=63
ARCADE_CABINETS={'left':60,'middle':59,'right':61}
ARCADE_SLOT_NAMES={'left':'Left cabinet','middle':'Middle cabinet','right':'Right cabinet'}
PUZZLLM=('puzzllm','PuzzLLM')
ARCADE_DEFAULTS={'left':('terminal-lander','Terminal Lander'),'middle':PUZZLLM,'right':('bashed-earth','Bashed Earth')}
_GAME_ID=re.compile(r'[a-z0-9][a-z0-9-]{0,39}')
# Hook for games a cabinet plays differently from `kilix games play`: game id
# to a callable (slot, title) returning the station's exit status. A later
# change registers 'kilix-pong' here to play Pong against an NPC.
ARCADE_LAUNCHERS={}


def arcade_title_ok(title):
    return isinstance(title,str) and 0<len(title)<32 and title==title.strip() and all(' '<=ch<='~' for ch in title)


def arcade_catalog():
    """(id, title) for each catalog game that is on, then PuzzLLM."""
    games=[]
    try:
        result=subprocess.run(['kilix','games','list'],stdin=subprocess.DEVNULL,capture_output=True,
                              text=True,errors='replace',timeout=30)
        lines=result.stdout.splitlines() if result.returncode==0 else []
    except (OSError,subprocess.TimeoutExpired):lines=[]
    for line in lines:
        if line.startswith('settings_file=') or '\t' not in line:continue
        key,title=line.split('\t',1);title=title.strip()
        game,_,state=key.partition('=')
        if state=='on' and _GAME_ID.fullmatch(game) and arcade_title_ok(title) and game!=PUZZLLM[0]:
            games.append((game,title))
    return games+[PUZZLLM]


def arcade_config():
    """slot -> (id, title); anything unknown or malformed keeps the default."""
    saved=state_read('arcade-cabinets.json',{})
    if not isinstance(saved,dict):saved={}
    titles=saved.get('titles') if isinstance(saved.get('titles'),dict) else {}
    config={}
    for slot,default in ARCADE_DEFAULTS.items():
        game=saved.get(slot)
        title=PUZZLLM[1] if game==PUZZLLM[0] else titles.get(game)
        ok=isinstance(game,str) and _GAME_ID.fullmatch(game) and arcade_title_ok(title)
        config[slot]=(game,title) if ok else default
    return config


def arcade_save(config):
    """arcade-cabinets.json for this side, arcade-cabinets.txt for the room's labels."""
    value={slot:config[slot][0] for slot in ARCADE_DEFAULTS}
    value['titles']={game:title for game,title in config.values()}
    state_write('arcade-cabinets.json',value)
    text=''.join(f'{slot}\t{config[slot][0]}\t{config[slot][1]}\n' for slot in ARCADE_DEFAULTS)
    BASE.mkdir(parents=True,exist_ok=True,mode=0o700)
    fd,temporary=tempfile.mkstemp(prefix='.arcade-cabinets.txt',dir=BASE)
    try:
        with os.fdopen(fd,'w') as f:f.write(text)
        os.replace(temporary,BASE/'arcade-cabinets.txt')
    finally:
        if os.path.exists(temporary):os.unlink(temporary)


def arcade_restore():
    for name in ('arcade-cabinets.json','arcade-cabinets.txt'):
        try:(BASE/name).unlink()
        except FileNotFoundError:pass


def arcade_setup():
    """The Game Room's wall screen: pick a cabinet, then its game."""
    while True:
        config=arcade_config()
        entries=[(f'{ARCADE_SLOT_NAMES[slot]}: {config[slot][1]}',slot) for slot in ARCADE_DEFAULTS]
        entries.append(('Restore the default games','restore'))
        slot=choose('Arcade setup',entries)
        if slot is None:return 0
        if slot=='restore':
            arcade_restore();print('The cabinets play their default games again.',flush=True);continue
        current=config[slot][0]
        games=arcade_catalog()
        if current not in [game for game,_ in games]:games.insert(0,config[slot])
        picked=choose(f'{ARCADE_SLOT_NAMES[slot]} game',
                      [(('* ' if game==current else '  ')+title+(' (current)' if game==current else ''),(game,title))
                       for game,title in games])
        if picked is None:continue
        config[slot]=picked;arcade_save(config)
        print(f'{ARCADE_SLOT_NAMES[slot]} now plays {picked[1]}.',flush=True)


def puzzllm():
    import zell_puzzllm
    print('Opening PuzzLLM…',flush=True)
    try:
        argv=[str(zell_puzzllm.launcher())]
        state=os.environ.get('PUZZLLM_STATE')
        if state:
            # The new tab inherits the Kilix broker's environment.
            argv=['env','PUZZLLM_STATE='+str(Path(state).expanduser().resolve()),*argv]
        status=open_tab(argv,title='PuzzLLM')
    except (OSError,RuntimeError,subprocess.TimeoutExpired) as error:
        print(f'Could not open PuzzLLM: {error}',flush=True)
        status=1
    if status:raise SystemExit(status)
    return 0


# ---- d3's Kilix Pong ----
# d3 (src/byte.c's second NPC) plays the right paddle. Only 2b keeps up on a
# small GPU; the larger models answer after the ball has gone.
PONG_MODELS=(('d3:2b','d3:2b (quick, recommended)'),('d3:4b','d3:4b (often answers late here)'),
             ('d3:9b','d3:9b (mostly answers late here)'),('d3:27b','d3:27b (very slow here)'),
             # Kilix Pong's other model players, each its own controller.
             ('needle2','Needle 2 (tiny and fast: the toughest)'),('needle3','Needle 3 (Kilix commands tune)'),
             ('lfm2','LFM2 (slow on the CPU)'),('qwen','Qwen 3.5 0.8B on llama.cpp (slow on the CPU)'))
PONG_NEEDS_BUILD=3


def pong_binary(environ=None,run=None):
    """A kilix-pong that has a d3 player: $ZELL_PONG, else kilix-pong on PATH
    when its --help mentions --d3-model. None when there is neither."""
    environ=os.environ if environ is None else environ
    run=run or subprocess.run
    path=environ.get('ZELL_PONG','').strip()
    if path:
        path=os.path.expanduser(path)
        return path if os.path.isfile(path) and os.access(path,os.X_OK) else None
    found=shutil.which('kilix-pong',path=environ.get('PATH'))
    if not found:return None
    try:
        result=run([found,'--help'],stdin=subprocess.DEVNULL,capture_output=True,text=True,errors='replace',timeout=10)
    except (OSError,subprocess.TimeoutExpired):return None
    return found if '--d3-model' in (result.stdout or '')+(result.stderr or '') else None


def pong_argv(binary,model,result):
    """d3's sizes play as the d3 controller; the others are controllers."""
    right=['d3','--d3-model',model] if model.startswith('d3:') else [model]
    return [binary,'--left','human','--right',*right,'--result-file',str(result)]


def d3_pong(model):
    """Open Kilix Pong against d3 in a tab. Exit 3: no Pong build with d3."""
    if model not in dict(PONG_MODELS):
        print(f'Unknown d3 model: {model}',flush=True);return 1
    binary=pong_binary()
    if not binary:
        print('d3 needs the new Kilix Pong build with the d3 player. Set ZELL_PONG to its kilix-pong.',flush=True)
        return PONG_NEEDS_BUILD
    BASE.mkdir(parents=True,exist_ok=True,mode=0o700)
    result=BASE/f'pong-result-{time.time_ns()}.json'
    status=open_tab([sys.executable,str(Path(__file__).resolve()),'--d3-match',binary,model,str(result)],
                    title='Kilix Pong vs d3')
    return 0 if status==0 else 1


def d3_npc_command(environ=None):
    """kilix-npc-llm's program for d3: ZELL_D3_BRAIN up to kilix-npc-llm,
    else the one Byte uses."""
    environ=os.environ if environ is None else environ
    words=environ.get('ZELL_D3_BRAIN','').split()
    for index,word in enumerate(words):
        if word.endswith('kilix-npc-llm'):return words[:index+1]
    return zell_reader.npc_command(environ)


def pong_result(path):
    """(result, d3, player, model) from d3's side, or None. result is win,
    loss or quit (no winner)."""
    try:value=json.loads(Path(path).read_text())
    except (OSError,ValueError):return None
    if not isinstance(value,dict):return None
    left,right,winner=value.get('left'),value.get('right'),value.get('winner')
    if not all(isinstance(n,int) and not isinstance(n,bool) and 0<=n<1000 for n in (left,right)):return None
    if winner not in ('left','right',None) or value.get('right_controller')!='d3':return None
    model=value.get('d3_model')
    if not isinstance(model,str) or model not in dict(PONG_MODELS):model=None
    result='quit' if winner is None else 'win' if winner=='right' else 'loss'
    return result,right,left,model


def d3_record(path,model,run=None):
    """Record a finished match with kilix-npc-llm and leave d3-last-match.txt
    for his reaction in the room. Returns the result tuple or None."""
    run=run or subprocess.run
    parsed=pong_result(path)
    if not parsed:return None
    result,mine,theirs,played=parsed
    played=played or model
    if result!='quit':
        command=[*d3_npc_command(),'scores','record','--character','d3','--game','pong',
                 '--result',result,'--score',f'{mine}-{theirs}','--model',played]
        try:
            done=run(command,stdin=subprocess.DEVNULL,capture_output=True,text=True,errors='replace',timeout=30)
            if done.returncode:print('Could not record the match: '+(done.stderr or done.stdout).strip()[-400:],flush=True)
        except (OSError,subprocess.TimeoutExpired) as error:
            print(f'Could not record the match: {error}',flush=True)
    match=Path(path).stem.rsplit('-',1)[-1]
    if not re.fullmatch(r'[0-9a-z-]{1,40}',match):match=str(time.time_ns())
    BASE.mkdir(parents=True,exist_ok=True,mode=0o700)
    fd,temporary=tempfile.mkstemp(prefix='.d3-last-match',dir=BASE)
    try:
        with os.fdopen(fd,'w') as f:f.write(f'{match}\t{result}\t{mine}-{theirs}\n')
        os.replace(temporary,BASE/'d3-last-match.txt')
    finally:
        if os.path.exists(temporary):os.unlink(temporary)
    try:Path(path).unlink()
    except OSError:pass
    return parsed


def d3_match(binary,model,result):
    """In the Pong tab: play, then record the result."""
    try:status=subprocess.call(pong_argv(binary,model,result))
    except OSError as error:
        print(f'Could not start Kilix Pong: {error}');return 1
    parsed=d3_record(result,model)
    if parsed:
        outcome,mine,theirs,_=parsed
        print({'win':f'd3 wins {mine}-{theirs}. gg!','loss':f'You beat d3 {theirs}-{mine}. gg!',
               'quit':'Match left unfinished; nothing recorded.'}[outcome])
    return status


def arcade_pong(slot,title):
    """A cabinet set to Kilix Pong: d3 on the right paddle, or the normal game."""
    how=choose(title,[('Play against d3','d3'),('Play the normal game','normal')])
    if how is None:return 0
    if how=='normal':return kilix_game('kilix-pong',title)
    model=choose('How big a brain does d3 bring?',[(label,model) for model,label in PONG_MODELS])
    if model is None:return 0
    status=d3_pong(model)
    if status:raise SystemExit(status)
    print('Kilix Pong is open in a new tab. d3: "No mercy!"',flush=True)
    return 0


ARCADE_LAUNCHERS['kilix-pong']=arcade_pong


def arcade_play(slot):
    game,title=arcade_config()[slot]
    if game in ARCADE_LAUNCHERS:return ARCADE_LAUNCHERS[game](slot,title)
    if game==PUZZLLM[0]:return puzzllm()
    return kilix_game(game,title)


def kilix_game(game,label):
    """Kilix's pinned build of a catalog game, in a new tab.

    `kilix games play` installs and builds the catalog's pinned game. The setup
    runs here first, so an install error is shown in the station window
    instead of a tab that closes at once.
    """
    print(f'Opening {label}…',flush=True)
    try:
        # The station's stdout carries dialogue frames. Keep build output off it.
        setup=subprocess.run(['kilix','games','play',game,'--setup-only'],stdin=subprocess.DEVNULL,
                             capture_output=True,text=True,errors='replace',timeout=1800)
        if setup.returncode:
            raise RuntimeError((setup.stderr or setup.stdout).strip()[-1600:] or f'setup exited {setup.returncode}')
        status=open_tab(['kilix','games','play',game],title=label)
    except (OSError,RuntimeError,subprocess.TimeoutExpired) as error:
        print(f'Could not open {label}: {error}',flush=True)
        status=1
    if status:raise SystemExit(status)
    return 0


# The Game Room's card table plays any of these catalog card games.
CARD_TABLE=66
# (catalog id, title, in a window inside Zell): terminal card games run in
# Zell's floating terminal; one without the flag opens in a Kilix tab.
CARD_GAMES=(('solitaire','Kilix Solitaire',True),)


def card_game_entry(entry):
    game,title,*rest=entry
    return game,title,bool(rest[0]) if rest else True


def card_table():
    """The card table's menu: each card game, then Never mind."""
    games={game:(title,inside) for game,title,inside in map(card_game_entry,CARD_GAMES)}
    entries=[(title,game) for game,(title,_) in games.items()]
    entries.append(('Never mind',None))
    game=choose('Card games',entries)
    if game is None:return 0
    title,inside=games[game]
    return card_window(game,title) if inside else kilix_game(game,title)


# The floating terminal says xterm-256color, whose terminfo names "\e[<" as
# curses' mouse key: a curses game that reads SGR clicks itself then gets
# KEY_MOUSE and loose digits. tmux-256color has the same colours and keys
# with the older mouse prefix, so the SGR report reaches the game whole.
CARD_WINDOW_TERM='tmux-256color'


def card_window_command(game):
    """Kilix's pinned build, booted in place. Without KITTY_LISTEN_ON (it is
    dropped from the environment) `kilix games play` runs the game in this
    terminal instead of asking Kilix for a new tab."""
    return ['env',f'TERM={CARD_WINDOW_TERM}','kilix','games','play',game]


def card_window(game,title):
    """A card game in Zell's floating terminal, over the Game Room.

    `kilix games play GAME --setup-only` installs or builds it first, so an
    install error is shown in the station window. Double Escape or the close
    button leaves; when the game exits the window closes."""
    print(f'Opening {title}…',flush=True)
    try:
        setup=subprocess.run(['kilix','games','play',game,'--setup-only'],stdin=subprocess.DEVNULL,
                             capture_output=True,text=True,errors='replace',timeout=1800)
        if setup.returncode:
            raise RuntimeError((setup.stderr or setup.stdout).strip()[-1600:] or f'setup exited {setup.returncode}')
    except (OSError,RuntimeError,subprocess.TimeoutExpired) as error:
        print(f'Could not open {title}: {error}',flush=True)
        raise SystemExit(1)
    ui=sys.modules.get(__name__) or SimpleNamespace(**globals())
    status=zell_terminal.terminal_loop(ui,card_window_command(game),
                                       title=title,
                                       window_title=title,game=True,unset_env=('KITTY_LISTEN_ON',))
    return 0 if status in (0,None) else status


# The Game Room's pool table. Kilix Billiards is not in the `kilix games`
# catalog, so it runs from a local build.
POOL_TABLE=64
BILLIARDS_DEFAULT='~/gpu_terminal/games/kilix-billiards/bin/kilix-billiards'


def local_game_binary(env,name,default):
    """$env if it names an executable, else name on PATH, else the default checkout."""
    def runnable(path):return bool(path) and os.path.isfile(path) and os.access(path,os.X_OK)
    chosen=os.environ.get(env)
    if chosen and runnable(os.path.expanduser(chosen)):return os.path.expanduser(chosen)
    found=shutil.which(name)
    if runnable(found):return found
    default=os.path.expanduser(default)
    return default if runnable(default) else None


def local_game_argv(binary,args,data_env,marker):
    """binary and its args; a build inside its checkout (bin/ beside marker)
    gets data_env set to the checkout root so it finds its data from anywhere."""
    argv=[binary,*args]
    root=Path(binary).resolve().parent.parent
    if Path(binary).resolve().parent.name=='bin' and (root/marker).is_dir():
        argv=['env',f'{data_env}={root}',*argv]
    return argv


def local_game(title,binary,argv,env,name,default):
    """A local build in a new Kilix tab, or how to point Zell at one."""
    print(f'Opening {title}…',flush=True)
    if not binary:
        print(f'{title} is not installed here. Build it, put {name} on PATH,\n'
              f'or set {env} to the executable (for example\n'
              f'{env}={default}).',flush=True)
        raise SystemExit(1)
    try:status=open_tab(argv,title=title)
    except (OSError,subprocess.TimeoutExpired) as error:
        print(f'Could not open {title}: {error}',flush=True)
        status=1
    if status:raise SystemExit(status)
    return 0


def billiards_binary():
    return local_game_binary('ZELL_BILLIARDS','kilix-billiards',BILLIARDS_DEFAULT)


def billiards_argv(binary):
    """Hot-seat 8-ball (--match, also its default mode) with the GPU renderer
    when there is one. A checkout build reads content/ from its root."""
    return local_game_argv(binary,['--match','--renderer=auto'],'KILIX_BILLIARDS_DATA_DIR','content')


def billiards():
    binary=billiards_binary()
    return local_game('Kilix Billiards',binary,binary and billiards_argv(binary),
                      'ZELL_BILLIARDS','kilix-billiards',BILLIARDS_DEFAULT)


# The Game Room's pinball machine: Kilix Pinball, also a local build.
PINBALL_MACHINE=68
PINBALL_DEFAULT='~/gpu_terminal/games/kilix-pinball/bin/kilix-pinball'


def pinball_binary():
    return local_game_binary('ZELL_PINBALL','kilix-pinball',PINBALL_DEFAULT)


def pinball_argv(binary):
    """Its title screen, with the GPU window when the session allows one
    (--renderer=auto, its default). A checkout build reads assets/ from its
    root (KILIX_PINBALL_DATA_DIR)."""
    return local_game_argv(binary,['--renderer=auto'],'KILIX_PINBALL_DATA_DIR','assets')


def pinball():
    binary=pinball_binary()
    return local_game('Kilix Pinball',binary,binary and pinball_argv(binary),
                      'ZELL_PINBALL','kilix-pinball',PINBALL_DEFAULT)


# The Meditation room's desk computer.
BONSAI_COMPUTER=62


def bonsai_image_command():
    """The installed Bonsai Image composer, found as Kilix 95 finds it."""
    name='kilix-bonsai-image'
    prefix=Path(os.environ.get('KILIX_BONSAI_PREFIX') or '~/.local').expanduser()
    for path in (shutil.which(name),prefix/'bin'/name,Path('~/.local/bin').expanduser()/name):
        if path and os.path.isfile(path) and os.access(path,os.X_OK):return str(path)
    return None


def bonsai_image():
    """Bonsai Image Generation, the composer Kilix 95's row opens, in a new tab.

    When it is not installed, `kilix bonsai --install-only` installs the Bonsai
    programs here first, so an install error is shown in the station window.
    """
    print('Opening Bonsai Image Generation…',flush=True)
    try:
        command=bonsai_image_command()
        if not command:
            # The station's stdout carries dialogue frames. Keep installer output off it.
            setup=subprocess.run(['kilix','bonsai','--install-only'],stdin=subprocess.DEVNULL,
                                 capture_output=True,text=True,errors='replace',timeout=1800)
            if setup.returncode:
                raise RuntimeError((setup.stderr or setup.stdout).strip()[-1600:] or f'install exited {setup.returncode}')
            command=bonsai_image_command()
            if not command:raise RuntimeError('the Bonsai install did not provide kilix-bonsai-image')
        status=open_tab([command],title='Bonsai Image')
    except (OSError,RuntimeError,subprocess.TimeoutExpired) as error:
        print(f'Could not open Bonsai Image Generation: {error}',flush=True)
        status=1
    if status:raise SystemExit(status)
    return 0


def desktop(station,action):
    ui=sys.modules.get(__name__) or SimpleNamespace(**globals())
    if station in KILIX_GAMES:return kilix_game(*KILIX_GAMES[station])
    if station==BONSAI_COMPUTER:return bonsai_image()
    # The Workshop hatch; the Game Room's cabinets play what the wall screen set.
    if station==57:return puzzllm()
    for slot,cabinet in ARCADE_CABINETS.items():
        if station==cabinet:return arcade_play(slot)
    if station==ARCADE_SETUP:return arcade_setup()
    if station==POOL_TABLE:return billiards()
    if station==PINBALL_MACHINE:return pinball()
    if station==CARD_TABLE:return card_table()
    if station==46:return zell_agents.switch(ui)
    if station==47:return zell_agents.updates(ui)
    if station in zell_os.STATIONS:return zell_os.hub(ui,zell_os.STATIONS[station],action)
    if station==45:
        muted=zell_audio.toggle_mute()
        if DIALOGUE:DIALOGUE.send('A',str(int(muted))+' '+str(int(zell_audio.state().get('dj_active',False))))
        return
    if station==0:return zell_os.hub(ui,'wizard',0)
    if station==2:
        if action==1:return zell_os.hub(ui,'merchant')
        if action==2:return zell_os.hub(ui,'admin',1)
        if action==3:return zell_os.hub(ui,'admin',0)
        if action==4:return zell_os.hub(ui,'signalman')
    if station==3 and action>=6:return zell_os.hub(ui,'housekeeper',action-6)
    if station==9 and action==5:return zell_os.hub(ui,'notices',0)
    if station==8 and action==5:
        return zell_os.hub(ui,'tinkerer',8)
    if station==48:
        import zell_mana
        return zell_mana.hub(ui,action)
    if station==31:
        from zell_secrets import hub
        return hub(sys.modules[__name__])
    if station==-1:
        ui=sys.modules[__name__]
        audio_monitor=zell_audio.MusicMonitor()
        import atexit,threading
        atexit.register(audio_monitor.close)
        audio_stop=threading.Event()
        def audio_updates():
            previous=None
            previous_yolo=None
            while not audio_stop.is_set():
                try:
                    audio=audio_monitor.poll()
                    value=str(int(audio.get('muted',False)))+' '+str(int(audio.get('dj_active',False)))
                    if value!=previous:DIALOGUE.send('A',value);previous=value
                except (OSError,ValueError,RuntimeError,subprocess.SubprocessError):pass
                # A room-entry request forces a fresh reading, even when the
                # file has not changed since the previous room visit.
                import select
                refresh=False
                if select.select([DIALOGUE.reader],[],[],.25)[0]:
                    request=os.read(DIALOGUE.reader.fileno(),128)
                    if not request:return
                    refresh=b'Y' in request
                yolo=zell_agents.yolo_state()
                if refresh or yolo!=previous_yolo:
                    DIALOGUE.send('Y',str(yolo));previous_yolo=yolo
        audio_thread=threading.Thread(target=audio_updates,daemon=True);audio_thread.start()
        def stop_monitor(_signum,_frame):
            audio_stop.set();audio_thread.join(timeout=1);audio_monitor.close();raise SystemExit(0)
        signal.signal(signal.SIGTERM,stop_monitor)
        signal.signal(signal.SIGHUP,stop_monitor)
        import zell_messages
        speech = zell_messages.StaminaSpeech()
        history_at, sent = 0, set()
        previous_fleet=None
        while True:
            status=vitals_snapshot()
            DIALOGUE.send('V',' '.join(str(status[k]) for k in ('health','stamina','mana','age_days','mana_age','os_health','dirty_files')))
            DIALOGUE.send('Z',str(status.get('updated_at',0)))
            spoken=speech.sample(status['stamina'])
            if spoken:
                DIALOGUE.send('E',f'{spoken[0]}\tKilix\t{spoken[1]}')
            if time.monotonic()>=history_at:
                rows=zell_messages.history(with_kind=True)
                for row in reversed(rows):
                    stamp,source,text,kind=row
                    if row not in sent and text:
                        DIALOGUE.send(kind,f'{stamp}\t{source}\t{text}')
                sent=set(rows)
                history_at=time.monotonic()+30

            DIALOGUE.send('J',str(status['restart_needed']))
            import zell_mana
            # L5 calls zell_provider_apply for the snapshot; the mana line follows it.
            zell_mana.send_console(DIALOGUE,BASE)
            zell_mana.refresh_in_background(ui)
            from zell_schedule import aggregate
            notices=aggregate();DIALOGUE.send('N',str(notices['count'])+' '+notices['text'])
            weather=zell_weather.snapshot()
            DIALOGUE.send('W',f"{weather['state']} {weather['icon']} {weather['temperature']}\n{weather['place']}\n{weather['condition']}")
            try:drives=zell_rooms.disks()
            except OSError:drives=[]
            bins=[]
            for index,disk in enumerate(drives[:8]):
                used=disk.get('used_percent');percent=round(used) if isinstance(used,(int,float)) else -1
                label=disk['label'] if index<7 or len(drives)<=8 else 'More drives (Enter)'
                label=' '.join(label.splitlines())[:95]
                bins.append(f'{percent} {label}')
            DIALOGUE.send('D','\n'.join(bins))
            try:
                import zell_fleets
                try:fleet_snapshot=zell_rooms._snapshot()
                except (OSError, RuntimeError, ValueError, TypeError, subprocess.TimeoutExpired):fleet_snapshot=None
                fleet_frame=zell_fleets.monitor_frame(fleet_snapshot)
                if fleet_frame and fleet_frame!=previous_fleet:
                    DIALOGUE.send('F',fleet_frame);previous_fleet=fleet_frame
            except (OSError, RuntimeError, ValueError, TypeError, subprocess.TimeoutExpired):
                pass
            time.sleep(5)
    if station==29:return zell_projects.hub(sys.modules[__name__])
    if station==30:
        import zell_fleets
        return zell_fleets.pilot_menu(sys.modules[__name__])
    if 15<=station<=19:return zell_rooms.screen(sys.modules[__name__],station-15)
    if 20<=station<=27:return zell_rooms.laundry(sys.modules[__name__],station-20)
    if station==49:
        shell=os.environ.get('SHELL') or '/bin/bash'
        if not Path(shell).is_file() or not os.access(shell,os.X_OK):shell='/bin/sh'
        from zell_terminal import terminal_loop
        return terminal_loop(ui,[shell,'-i'],title='Workshop computer')
    if station==56:
        # The Command computer: a shell in the folder of scripts that set mana by hand.
        from zell_terminal import terminal_loop
        return terminal_loop(ui,command_computer(),title='Command computer')
    if station==12:return neuronte_shell()
    if station==1:return logs(action)
    if station==2:return admin(action)
    if station==3:return housekeeping(action)
    if station==4:return music(action)
    if station==5:return library(action)
    if station==6:return run(['kilix-tui'],pause=False)
    if station==7:return run(['kilix','shell'],pause=False)
    if station==8:
        if action==4:return zell_weather.report(sys.modules[__name__])
        if action==0:return applications()
        if action==1:return open_file(file_pick(Path.home()))
        if action==2:return open_file(file_pick(Path.home()/'Downloads'))
        if action==3:
            url=input('HTTP(S) URL: ').strip()
            if valid_url(url):return run(['xdg-open',url])
            print('Invalid URL.');return
    if station==9:return notes(action)
    if station==11:
        if action==2:return zell_vitals.request_mana(sys.modules[__name__])
        if action==1:return health()
        now=datetime.datetime.now()
        return page_text(now.strftime('%A %d %B %Y, %H:%M:%S')+'\n\n'+calendar.month(now.year,now.month))
    raise ValueError('Unknown station')

MANA_SCRIPTS=Path(__file__).resolve().parent/'mana'

def command_computer(shell=None):
    """The Command computer's shell: started in the mana scripts' folder, with
    that folder first on PATH and this Zell's state folder named for them."""
    shell=shell or os.environ.get('SHELL') or '/bin/bash'
    if not Path(shell).is_file() or not os.access(shell,os.X_OK):shell='/bin/sh'
    script=('cd -- "$1" || exit 1\nPATH="$1:$PATH"\nKILIX_ZELL_STATE="$2"\nexport PATH KILIX_ZELL_STATE\n'
            'printf \'%s\\n\' "Mana scripts are in this folder: set-mana, show-mana, clear-mana." '
            '"Example: set-mana codex 62   (the percentage left)" "If your shell does not find one, start it with ./ as in ./set-mana" ""\nexec "$3" -i')
    return ['/bin/sh','-c',script,'command-computer',str(MANA_SCRIPTS),str(Path(BASE).resolve()),shell]

_INSTALL_CHROME_DEB='google-chrome-stable_current_amd64.deb'

def theater_install_action_ok(browser,action,deb=None):
    """Accept one fixed install action. A helper command list is not an action."""
    if not isinstance(browser,str) or not isinstance(action,str):return False
    if browser=='chrome':
        return action=='install-chrome-deb' and deb==_INSTALL_CHROME_DEB
    if deb not in (None,''):return False
    if browser=='firefox-esr':return action=='install-firefox-esr'
    if browser=='chromium':return action=='install-chromium'
    return False

def theater_install_command(payload):
    """Launch the sibling installer with the validated action and nothing else."""
    if not isinstance(payload,dict) or 'argv' in payload:return None
    browser=payload.get('browser')
    action=payload.get('action')
    if not theater_install_action_ok(browser,action,payload.get('deb')):return None
    script=Path(__file__).resolve().with_name('zell_theater_install.py')
    return [sys.executable,str(script),action]

if __name__=='__main__':
    if len(sys.argv)>2 and sys.argv[1]=='--terminal':
        argv=fit_neuronte(json.loads(sys.argv[2]))
        zell_debug.log('tab.command',argv=argv)
        try:
            status=subprocess.call(argv)
            input(f'\nCommand exited {status}. Enter to close this tab... ')
        except (EOFError,KeyboardInterrupt):pass
        raise SystemExit(0)
    if len(sys.argv)==3 and sys.argv[1]=='--d3-pong':
        raise SystemExit(d3_pong(sys.argv[2]))
    if len(sys.argv)==5 and sys.argv[1]=='--d3-match':
        try:status=d3_match(*sys.argv[2:5])
        except KeyboardInterrupt:status=130
        raise SystemExit(status)
    if '--theater-install' in sys.argv:
        try:
            at=sys.argv.index('--theater-install')
            if at+1>=len(sys.argv):raise SystemExit(1)
            payload=json.loads(sys.argv[at+1])
            if not isinstance(payload,dict) or 'argv' in payload:raise SystemExit(1)
            title=payload.get('title')
            if not isinstance(title,str) or not title:title='Theater install'
            command=theater_install_command(payload)
            if command is None:raise SystemExit(1)
            DIALOGUE=Dialogue();DIALOGUE.install()
            code=zell_terminal.terminal_loop(sys.modules[__name__],command,title=title)
            raise SystemExit(0 if code==0 else 1)
        except SystemExit:
            raise
        except (OSError,ValueError,TypeError,KeyError):
            raise SystemExit(1)
    if '--dialogue' in sys.argv:
        DIALOGUE=Dialogue();DIALOGUE.install()
    try:
        station,action=map(int,sys.argv[1:3])
        if DIALOGUE:
            from zell_journal import recorder
            DIALOGUE.record=recorder(sys.modules[__name__],station)
        zell_debug.log('helper.start',station=station,action=action,dialogue=bool(DIALOGUE))
        if not DIALOGUE:print('\033[2J\033[H'+'ZELL NEURONTE 0.1.1 / DESKTOP SERVICES\n')
        desktop(station,action)
        zell_debug.log('helper.done')
    except (EOFError,KeyboardInterrupt):zell_debug.log('helper.cancelled')
    except (OSError,ValueError,subprocess.TimeoutExpired) as error:
        zell_debug.error('helper.failed')
        print(f'Could not complete the action: {error}')
    except SystemExit as stop:
        # Asked to stop (the vitals monitor on SIGTERM) or done with a code:
        # an exit, not a crash.
        zell_debug.log('helper.done' if stop.code in (0,None) else 'helper.exit',code=stop.code)
        raise
    except BaseException:
        zell_debug.error('helper.crashed')
        raise
    if not DIALOGUE and len(sys.argv)>1 and sys.argv[1] not in {'6','7'}:
        try:input('\nEnter to return to the cave... ')
        except (EOFError,KeyboardInterrupt):pass
