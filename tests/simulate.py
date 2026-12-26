"""Runs the compiled app against a pretend PS4. Usage: simulate.py SIM_EXE FONT CONFIG_INI PLUGINS_INI WORK_FOLDER"""
import hashlib, os, pathlib, re, shutil, sqlite3, struct, subprocess, sys, zlib

exe, font, config, plugins, work = map(pathlib.Path, sys.argv[1:])
assets = pathlib.Path(__file__).parent.parent / 'assets'
OFF, PLUGINS = config.read_bytes(), plugins.read_bytes()
CONFIG = OFF.replace(b'PluginLoader_Enabled = 0', b'PluginLoader_Enabled = 1')
assert CONFIG != OFF
AFR = b'/data/GoldHEN/plugins/afr.prx='
OURS, STORE = b'/data/GoldHEN/plugins/coreps4.prx=true\r\n', b'store plugin'
STORE_PATH = 'data/GoldHEN/plugins/coreps4.prx'
APP_DB = 'system_data/priv/mms/app.db'
failures = 0

def check(ok, what):
    global failures
    failures += not ok
    print('pass ' if ok else 'FAIL ', what)

def sfo(title_id, name, app, version):
    keys, values, entries = b'', b'', b''
    for key, value in (('APP_VER', app), ('TITLE', name), ('TITLE_ID', title_id), ('VERSION', version)):
        data = value.encode() + b'\0'
        entries += struct.pack('<HHIII', len(keys), 0x204, len(data), len(data), len(values))
        keys += key.encode() + b'\0'
        values += data
    return b'\0PSF' + struct.pack('<IIII', 0x101, 20 + 64, 20 + 64 + len(keys), 4) + entries + keys + values

def package(*updates):
    """The readable start of a PS4 package holding only its update list, given as (package number, text) pairs"""
    text = ''.join(f'<changes app_ver="{number}">\n<![CDATA[\n{line}\n]]>\n</changes>\n' for number, line in updates).encode()
    entries = [(0x1000, 0x80000000, b'secret'), (0x1260, 0, text)]
    table, data = b'', b''
    for kind, flags, content in entries:
        table += struct.pack('>6IQ', kind, 0, flags, 0, 0x1000 + len(data), len(content), 0)
        data += content
    return (b'\x7fCNT' + bytes(12) + struct.pack('>III', len(entries), 0, 0x200)).ljust(0x200, b'\0') + table.ljust(0xe00, b'\0') + data

class Console:
    def __init__(self, name, games):
        self.root = work / name
        if self.root.exists(): shutil.rmtree(self.root)
        for path, data in {'app0/assets/fonts/Gontserrat-Regular.ttf': font.read_bytes(), 'data/GoldHEN/config.ini': CONFIG,
                           'data/GoldHEN/plugins.ini': PLUGINS, 'data/GoldHEN/plugins/afr.prx': b'x'}.items(): self.put(path, data)
        for file in [*(assets / 'stock').iterdir(), *(assets / 'patched').iterdir(), assets / 'logo.rgba']: self.put('app0/assets/misc/' + file.name, file.read_bytes())
        self.put('app0/assets/misc/coreps4.prx', STORE)
        (self.root / 'user/app').mkdir(parents=True)
        for title_id, *details in games:
            (self.root / 'user/app' / title_id).mkdir()
            self.put(f'system_data/priv/appmeta/{title_id}/param.sfo', sfo(title_id, *details))
        self.put(APP_DB, b'')
        with sqlite3.connect(self.root / APP_DB) as db:
            db.execute('CREATE TABLE tbl_appinfo(titleId TEXT NOT NULL,key INT NOT NULL,val,PRIMARY KEY(titleId, key))')
            for title_id, name, app, version in games:
                db.executemany('INSERT INTO tbl_appinfo VALUES(?,?,?)', [(title_id, 'TITLE', name), (title_id, 'APP_VER', app), (title_id, 'VERSION', version)])
            # Leave remains of old rows behind, as a real console has
            db.execute('CREATE TABLE spare AS SELECT * FROM tbl_appinfo')
            db.execute("UPDATE spare SET val='01.58' WHERE key='APP_VER'")
            db.executemany('INSERT INTO spare VALUES(?,?,?)', [('CUSA07022', 'APP_VER', '01.57')] * 900)
            db.commit(); db.execute('DROP TABLE spare')
        db.close()
    def block(self, title_id, version):
        """Leaves the console as v1.00 did after Apply"""
        db = sqlite3.connect(self.root / APP_DB)
        db.execute("UPDATE tbl_appinfo SET val='99.99' WHERE titleId=? AND key='APP_VER'", (title_id,)); db.commit(); db.close()
        self.put(f'data/core-ps4/blocked-updates-{title_id}', version.encode())
    def rows(self):
        db = sqlite3.connect(self.root / APP_DB)
        found = db.execute('SELECT titleId, key, val FROM tbl_appinfo').fetchall(), db.execute('PRAGMA integrity_check').fetchone()[0]
        db.close()
        return {(title, key): value for title, key, value in found[0]}, found[1]
    def put(self, path, data):
        (self.root / path).parent.mkdir(parents=True, exist_ok=True)
        (self.root / path).write_bytes(data)
    def get(self, path):
        file = self.root / path
        return file.read_bytes() if file.is_file() else None
    def pak(self, title_id): return self.get(f'data/GoldHEN/AFR/{title_id}/engine/content/paks/coreps4_9_p.pak')
    def run(self, keys, **env):
        done = subprocess.run([exe], env={**os.environ, 'SIM_ROOT': str(self.root), 'SIM_KEYS': keys, **env}, capture_output=True, text=True, timeout=60)
        if done.returncode: check(False, f'{self.root.name} exited with {done.returncode} {done.stdout}')
        for shot in self.root.glob('shot*.ppm'):
            data = shot.read_bytes()[len(b'P6\n1920 1080\n255\n'):]
            rows = b''.join(b'\0' + data[y * 5760:(y + 1) * 5760] for y in range(1080))
            chunk = lambda kind, body: struct.pack('>I', len(body)) + kind + body + struct.pack('>I', zlib.crc32(kind + body))
            shot.with_suffix('.png').write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', 1920, 1080, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(rows, 1)) + chunk(b'IEND', b''))
            shot.unlink()
        return done.stdout

START = 0x4000
def full_app(number):
    """The start of a full Core-PS4 package, and its content digest"""
    digest = hashlib.sha256(b'full app %d' % number).digest()
    return (b'\x7fCNT' + bytes(12) + struct.pack('>III', 1, 0, 0x200)).ljust(0x200, b'\0') + struct.pack('>6IQ', 0x80, 0, 0, 0, 0x400, 0x180, 0).ljust(0x200, b'\0') + bytes(32) + digest + bytes(0x140 + START), digest.hex()

KEY = [int(x, 16) for x in re.findall('[0-9a-f]{512}', (pathlib.Path(__file__).parent / 'test_key.h').read_text())]
def publish(folder, app, pack, settings='', data=b'new app', forged=False, starts={}):
    """Plays the update page, signed with the test key"""
    folder.mkdir(parents=True, exist_ok=True)
    bases = ''.join(f'base={base} {hashlib.sha256(start).hexdigest()}\n' for base, start in starts.items())
    for base, start in starts.items(): (folder / f'Core-PS4-v{app.lstrip("0")}-{base[:8]}.start').write_bytes(start)
    body = f'app={app}\nsize={len(data)}\nsha256={hashlib.sha256(data).hexdigest()}\n{bases}pack={pack}\n{settings}'.encode()
    block = b'\0\1' + b'\xff' * 202 + b'\0' + bytes.fromhex('3031300d060960864801650304020105000420') + hashlib.sha256(body).digest()
    signature = pow(int.from_bytes(block, 'big'), KEY[1], KEY[0]) ^ forged
    (folder / 'latest.txt').write_bytes(f'signature={signature:0512x}\n'.encode() + body)
    (folder / f'Core-PS4-v{app.lstrip("0")}.pkg').write_bytes(data)
    return str(folder)

APPLY, LAUNCH, RESTORE = 'DRX', 'RRX', 'RRDX'  # The cursor starts on Host
OTHERS = [(f'CUSA{i:05}', f'Another game {i:02}', '01.00', '01.00') for i in range(12)]
RETAIL = ('CUSA07022', 'Fortnite', '01.59', '01.00')

ps4 = Console('retail', [*OTHERS, RETAIL])
vanilla = ps4.rows()
original_list = ps4.get(APP_DB)
out = ps4.run('!' + APPLY + '!')
check(ps4.pak('CUSA07022') is not None, 'Retail 4.1 is found and patched')
check(ps4.get(APP_DB) == original_list, 'Apply never touches the app list')
check(ps4.get('data/GoldHEN/config.ini') == CONFIG, 'config.ini is never changed')
check(ps4.get('data/GoldHEN/plugins.ini') == PLUGINS.replace(b'[CUSA07022]\r\n' + AFR + b'false', b'[CUSA07022]\r\n' + OURS + AFR + b'true') != PLUGINS, 'Only the Fortnite lines change in plugins.ini')
check(ps4.get(STORE_PATH) == STORE, 'The store plugin is installed')
check(f'CHMOD /{STORE_PATH} 777' in out, 'The store plugin may run')
check(f'CHMOD /{STORE_PATH} 777' in ps4.run(APPLY + '!'), 'Applying again repairs a store plugin that may not run')
check(ps4.get('data/GoldHEN/plugins.ini.core-backup') == PLUGINS, 'Original settings are backed up')
check('LAUNCH CUSA07022 user=1' in ps4.run(LAUNCH + '!'), 'Apply and launch starts the right game with raised permissions')
ps4.run(LAUNCH + '!', SIM_LAUNCH='0x8094000F')
ps4.run(RESTORE + '!')
check(ps4.pak('CUSA07022') is None and not (ps4.root / 'data/GoldHEN/AFR/CUSA07022').exists(), 'Restore removes the patch and its folders')
check(ps4.rows() == vanilla, 'Purge leaves the app list alone')
check(ps4.get('data/GoldHEN/config.ini') == CONFIG and ps4.get('data/GoldHEN/plugins.ini') == PLUGINS, 'Restore returns both settings files to the exact original')
check(ps4.get(STORE_PATH) is None, 'Restore removes the store plugin')

ps4 = Console('repair', [*OTHERS, RETAIL]); healthy = ps4.rows(); ps4.block('CUSA07022', '01.59')
check(ps4.rows() != healthy, 'Test console starts out blocked, as v1.00 left it')
ps4.run('!')
check(ps4.rows() == healthy and ps4.get('data/core-ps4/blocked-updates-CUSA07022') is None, 'Opening the app repairs a game that v1.00 blocked')
ps4 = Console('busy-list', [RETAIL]); ps4.block('CUSA07022', '01.59')
ps4.put(APP_DB + '-journal', bytes.fromhex('d9d505f920a163d7') + bytes(504))
before = ps4.get(APP_DB); out = ps4.run(LAUNCH + '!')
check(ps4.get(APP_DB) == before and 'LAUNCH' not in out and ps4.get('data/core-ps4/blocked-updates-CUSA07022') == b'01.59', 'The app list is left alone while the PS4 is changing it, and the game is not started')
(ps4.root / (APP_DB + '-journal')).unlink(); check('LAUNCH' in ps4.run(LAUNCH) and ps4.rows()[0]['CUSA07022', 'APP_VER'] == '01.59', 'The repair is finished next time')
ps4 = Console('rebuilt-list', [RETAIL]); original = ps4.get(APP_DB); ps4.put('data/core-ps4/blocked-updates-CUSA07022', b'01.59'); ps4.run('!')
check(ps4.get(APP_DB) == original, 'Nothing changes if the PS4 rebuilt its app list')

ps4 = Console('loader-off', [RETAIL]); ps4.put('data/GoldHEN/config.ini', OFF)
check('LAUNCH' not in ps4.run('!' + LAUNCH + '!') and ps4.pak('CUSA07022') is None and ps4.get('data/GoldHEN/config.ini') == OFF, 'With the loader off, nothing is patched, started or switched on')
ps4.put('data/GoldHEN/config.ini', CONFIG)
check('LAUNCH' in ps4.run(LAUNCH), 'Launches at once when the loader is on')
ps4 = Console('find-after', [RETAIL]); check('LAUNCH' in ps4.run(LAUNCH, SIM_FIND='after'), 'Launch function found only after raising permissions')
ps4 = Console('find-never', [RETAIL]); check('LAUNCH' not in ps4.run(LAUNCH + '!', SIM_FIND='never') and ps4.pak('CUSA07022') is not None, 'Launch function missing: still applied, no crash')
ps4 = Console('other-hen', [RETAIL])
check('LAUNCH' not in ps4.run(LAUNCH + '!', SIM_GOLDHEN='0'), 'Says so when GoldHEN is not running')
ps4 = Console('no-goldhen', [RETAIL]); shutil.rmtree(ps4.root / 'data/GoldHEN'); ps4.run(APPLY + '!')
check(not (ps4.root / 'data/GoldHEN').exists(), 'Changes nothing if GoldHEN was never installed')
ps4 = Console('extra', [RETAIL])
ps4.run('[!R!RUR]![RRR]' + APPLY)  # Core > Lawin > Neonite, then Updates, which Right leaves alone, then three more steps
check(b'backend=neonite' in ps4.get('data/core-ps4/settings.ini'), 'Extra settings are saved')
check(b'ServerAddr="ws://192.168.1.2"\nServerPort=80' in ps4.pak('CUSA07022') and b'ChatWidget' in ps4.pak('CUSA07022'), 'Extra settings reach the patch')
ps4 = Console('checkout', [RETAIL]); CHECKOUT = 'data/core-ps4/checkout.txt'
ps4.run(APPLY); plain = ps4.pak('CUSA07022')
check(ps4.get(CHECKOUT) is None and b'\nHangDuration=30' in plain, 'The checkout page is off until the player turns it on')
ps4.run('[DX!]' + APPLY)
check(ps4.get(CHECKOUT) == b'http://192.168.1.2:5595' and b'\nHangDuration=0' in ps4.pak('CUSA07022') and b'\nHangDuration=30' not in ps4.pak('CUSA07022'), 'Turned on, the plugin is told the address and the game may wait')
ps4.run('[X]' + APPLY); check(ps4.get(CHECKOUT) is None and ps4.pak('CUSA07022').count(b'\nHangDuration=30') == 1, 'Lawin has no checkout page')
ps4.run('[XX]' + APPLY); ps4.run('[DX]' + APPLY)
check(ps4.get(CHECKOUT) is None and ps4.pak('CUSA07022') == plain, 'Turned off again, everything is as before')
ps4.run('[DX]' + APPLY); ps4.run(RESTORE); check(ps4.get(CHECKOUT) is None, 'Purge removes the checkout address')
ps4 = Console('admin', [RETAIL]); out = ps4.run('[[' + '!X' + 'XDX' + '......' + '!X!')
check(out.count('PAGE http://192.168.1.2:5595/admin/console\n') == 2, 'The remote admin panel opens, ignores buttons meanwhile, and opens again')
check('PAGE' not in ps4.run('[[X!', SIM_PAGE='0') and 'PAGE' not in ps4.run('[X' + '[X!'), 'No admin page without the PS4 window, or for another backend')
old = Console('old-settings', [RETAIL]); old.run(APPLY); on = old.pak('CUSA07022')
old.put('data/core-ps4/settings.ini', old.get('data/core-ps4/settings.ini').replace(b'selected=1', b'selected=1\nconsole=0\nskip_psn=0')); old.run(APPLY)
check(b'skip_psn' not in on and old.pak('CUSA07022') == on, 'Options turned off in v1.03 are on again')

WAIT = '.' * 40
OWN = re.search('app_version = "(.{5})"', (pathlib.Path(__file__).parent.parent / 'src/screen.h').read_text(encoding='utf-8'))[1]
NEXT = f'{float(OWN) + 0.01:05.2f}'
NEXT_PKG = f'Core-PS4-v{NEXT.lstrip("0")}.pkg'
ps4 = Console('updates', [RETAIL]); web = work / 'web'
ps4.run(APPLY + WAIT + '!'); first = ps4.pak('CUSA07022')
page = publish(web, OWN, 1, '> UserEngine.ini 4.1\n[SystemSettings]\nr.Pack=1\n', forged=True)
ps4.run(WAIT, SIM_WEB=page)
check(ps4.pak('CUSA07022') == first and ps4.get('data/core-ps4/updates.txt') is None, 'A forged update is ignored')
page = publish(web, OWN, 1, '> UserEngine.ini 4.1\n[SystemSettings]\nr.Pack=1\n')
ps4.run(WAIT + '!', SIM_WEB=page)
check(b'r.Pack=1' in ps4.pak('CUSA07022'), 'A new game patch replaces the installed one when the app opens')
page = publish(web, OWN, 2, '> UserEngine.ini 4.1\n[SystemSettings]\nr.Pack=2\n')
ps4.run(WAIT, SIM_WEB=page)
check(b'r.Pack=2' in ps4.pak('CUSA07022') and b'r.Pack=1' not in ps4.pak('CUSA07022'), 'The next one overwrites it completely')
second = ps4.pak('CUSA07022'); ps4.run(WAIT + APPLY)
check(ps4.pak('CUSA07022') == second, 'The game patch still applies without internet')
ps4.run(WAIT, SIM_WEB=publish(work / 'old', OWN, 1, '> UserEngine.ini 4.1\n[SystemSettings]\nr.Pack=1\n'))
check(ps4.pak('CUSA07022') == second, 'An older game patch is not taken')
package_data = os.urandom(300000)
APPS = [full_app(n) for n in range(4)]
STARTS = {digest: os.urandom(START) for _, digest in APPS[:3]}  # The fourth full app is too old for this update
page = publish(web, NEXT, 2, data=package_data, starts=STARTS)
GET, FAR = WAIT + '[UX' + WAIT + '!', f'{float(OWN) + 0.07:05.2f}'
for n, (app, digest) in enumerate(APPS[:3]):
    ps4.put('user/app/CORE00001/app.pkg', app); out = ps4.run(GET, SIM_WEB=page)
    check(ps4.get(f'data/pkg/{NEXT_PKG}') == STARTS[digest] + package_data[START:], f'The update is made to fit full app {n}')
    check(f'INSTALL /user/data/pkg/{NEXT_PKG} PS4GP IV0000-CORE00001_00-COREPS4COMP00001 {len(package_data)}\nSTART 5' in out, f'The PS4 is asked to install it over full app {n}')
FAR_PKG = f'Core-PS4-v{FAR.lstrip("0")}.pkg'
check('INSTALL /user/data/pkg/' + FAR_PKG in ps4.run(GET, SIM_WEB=publish(work / 'far', FAR, 2, data=package_data, starts=STARTS)) and ps4.get(f'data/pkg/{FAR_PKG}') == STARTS[APPS[2][1]] + package_data[START:], 'An app several versions behind goes straight to the newest')
(ps4.root / f'data/pkg/{FAR_PKG}').unlink()
out = ps4.run(GET, SIM_WEB=page, SIM_INSTALL='0x80990088')
check('START' not in out and ps4.get(f'data/pkg/{NEXT_PKG}') is not None, 'If the PS4 will not install it, the file is kept for the Package Installer')
def refused(what):
    out = ps4.run(GET, SIM_WEB=page); check('INSTALL' not in out and not list((ps4.root / 'data/pkg').iterdir()), what)
(ps4.root / f'data/pkg/{NEXT_PKG}').unlink()
for name, content in {'too old': APPS[3][0], 'damaged': b'junk' * 200, 'cut short': APPS[0][0][:0x410]}.items():
    ps4.put('user/app/CORE00001/app.pkg', content); refused(f'Nothing is downloaded when the full app is {name}')
ps4.put('user/app/CORE00001/app.pkg', APPS[0][0]); piece = web / f'Core-PS4-v{NEXT.lstrip("0")}-{APPS[0][1][:8]}.start'
piece.write_bytes(bytes(START)); refused('A swapped start piece is refused')
piece.unlink(); refused('A missing start piece is refused')
piece.write_bytes(STARTS[APPS[0][1]]); (web / NEXT_PKG).write_bytes(package_data[:-1] + b'?'); refused('A damaged or swapped app download is deleted')
ps4 = Console('not-applied', [RETAIL]); ps4.run(WAIT + '[!', SIM_WEB=page)
check(ps4.pak('CUSA07022') is None, 'An update never patches a game that was not patched')

ps4 = Console('old-numbers', [RETAIL]); ps4.put('user/app/CORE00001/app.pkg', APPS[0][0]); ps4.run(WAIT + '[UX' + WAIT + '!', SIM_WEB=publish(work / 'renumbered', '02.01', 0))
check(not (ps4.root / 'data/pkg').exists() or not list((ps4.root / 'data/pkg').iterdir()), 'The old v02.01 is not offered as an update')
ps4.run(WAIT + '[UX' + WAIT + '!', SIM_WEB=publish(work / 'renumbered', NEXT, 0, data=package_data, starts=STARTS))
check(ps4.get(f'data/pkg/{NEXT_PKG}') == STARTS[APPS[0][1]] + package_data[START:], 'After seeing v02.01, the next version is still offered')

ps4 = Console('already-on', [RETAIL])
on = PLUGINS.replace(b'[CUSA07022]\r\n' + AFR + b'false', b'[CUSA07022]\r\n' + AFR + b'true')
ps4.put('data/GoldHEN/plugins.ini', on)
ps4.run(APPLY); ps4.run(RESTORE)
check(ps4.get('data/GoldHEN/plugins.ini') == on, 'Restore keeps a redirector the player had already turned on')

ps4 = Console('renamed', [*OTHERS, ('CUSA07022', 'Fortnite', '02.02', '01.01'), ('FORT00041', 'Fortnite', '01.00', '01.59')])
ps4.put('user/app/CUSA07022/app.pkg', package(('02.02', '7.40 Release - Stability fixes'), ('02.01', '7.30.1 Release - Stability fixes')))
ps4.run(APPLY)
check(ps4.pak('FORT00041') is not None and ps4.pak('CUSA07022') is None, 'Renamed fpkg 4.1 is chosen over a newer Fortnite')
check(b'[FORT00041]\r\n' + OURS + AFR + b'true' in ps4.get('data/GoldHEN/plugins.ini'), 'Renamed game gets its own redirector entry')
ps4.run('LXDX' + APPLY + '!')
check(ps4.pak('CUSA07022') is None, 'A different version asks before patching')
ps4.run(APPLY + 'X!')
check(ps4.pak('CUSA07022') is not None, 'A second press patches it anyway, and the picked game was remembered')
ps4.run(RESTORE)
check(ps4.pak('CUSA07022') is None and ps4.get(STORE_PATH) == STORE and ps4.get('data/GoldHEN/plugins.ini').count(OURS) == 1, 'Purging one game leaves the store plugin for the other')
ps4.run(APPLY + 'X!')
check(b'UserEngine.ini' in ps4.pak('CUSA07022') and b'DefaultEngine.ini' not in ps4.pak('CUSA07022') and b'DefaultEngine.ini' in ps4.pak('FORT00041'), '7.40 gets the any-version patch, 4.1 keeps its own')
ps4.run(RESTORE + '!')
check(b'PluginLoader_Enabled = 1' in ps4.get('data/GoldHEN/config.ini') and ps4.pak('FORT00041') is not None, 'Restoring one copy leaves the other working')

ps4 = Console('not-found', [*OTHERS, ('ABCD12345', 'My Renamed Game', '01.00', '01.59')])
ps4.run('!RDDDD!X!' + APPLY + 'X!')  # The 13th game in the list
check(b'ChatWidget' in (ps4.pak('ABCD12345') or b''), 'A hand-picked 4.1 is recognised and gets the full patch')
check((ps4.root / 'data/GoldHEN/AFR').is_dir() and len(list((ps4.root / 'data/GoldHEN/AFR').iterdir())) == 1, 'Player can pick any installed game when Fortnite is missing')

ps4 = Console('updated', [('CUSA07022', 'Fortnite', '02.04', '01.00')])
ps4.put('user/app/CUSA07022/app.pkg', package((NEXT, 'Bug fixes')))
ps4.put('user/patch/CUSA07022/patch.pkg', package(('02.04', '7.40.2 Release - Stability fixes')))
ps4.run('!' + APPLY + '!X!')
check(b'UserEngine.ini' in (ps4.pak('CUSA07022') or b''), 'Reads the version from an installed update')
ps4 = Console('not-in-core', [('CUSA07022', 'Fortnite', '01.61', '01.00')])
ps4.put('user/app/CUSA07022/app.pkg', package(('01.61', '4.3.0 Release - Stability fixes')))
ps4.run('!')
for name, content in {'cut-short': package(('01.61', '4.3.0 Release'))[:0x220], 'not-a-package': b'junk' * 200, 'huge-count': b'\x7fCNT' + b'\xff' * 64}.items():
    ps4 = Console(name, [('CUSA07022', 'Fortnite', '01.61', '01.00')])
    ps4.put('user/app/CUSA07022/app.pkg', content)
    ps4.run(APPLY + '!')
    check(ps4.pak('CUSA07022') is None, f'A {name} package asks before patching and does not crash')

ps4 = Console('blocked', [RETAIL])
(ps4.root / 'data/GoldHEN/AFR/CUSA07022/fortnitegame/content/paks').mkdir(parents=True)
ps4.run(APPLY + '!')
check(ps4.pak('CUSA07022') is None and ps4.get('data/GoldHEN/config.ini') == CONFIG, 'Refuses while an old AFR folder would hide the game')

ps4 = Console('no-afr', [RETAIL]); (ps4.root / 'data/GoldHEN/plugins/afr.prx').unlink(); ps4.run(APPLY + '!')
check(ps4.pak('CUSA07022') is None and ps4.get('data/GoldHEN/config.ini') == CONFIG, 'Changes nothing if AFR is not installed')

SETTINGS = 'data/core-ps4/settings.ini'
ps4 = Console('keyboard', [RETAIL])
# Buttons pressed while the keyboard is open must not reach the menu.
out = ps4.run('RX' + 'XDDX' + '......' + '!', SIM_TEXT='192.168.1.50:3550')
check('KEYBOARD 192.168.1.2:5595' in out and out.count('KEYBOARD') == 1, 'Keyboard opens once, showing the current address')
check(b'address=192.168.1.50\nport=3550' in ps4.get(SETTINGS) and ps4.pak('CUSA07022') is None, 'Typed address is saved and menu buttons are ignored meanwhile')
before = ps4.get(SETTINGS)
ps4.run('RX' + '......' + '!', SIM_TEXT='300.1.1.1:80')
check(ps4.get(SETTINGS) == before, 'A bad typed address changes nothing')
ps4.run('RX' + '......')
check(ps4.get(SETTINGS) == before, 'Cancelling the keyboard changes nothing')
def saved_hosts(): return [tuple(re.findall(rb'(?:name|address|port)=(.*)', part)) for part in ps4.get(SETTINGS).split(b'[Host]')[1:]]
TYPED = '.' * 12
ps4 = Console('hosts', [RETAIL]); ps4.run(APPLY)
start = saved_hosts()
out = ps4.run(']!DS' + TYPED + '!', SIM_TEXT=' My PC ')
check('KEYBOARD Host 2' in out and saved_hosts() == [start[0], (b'My PC', *start[1][1:]), *start[2:]], 'Renames a host, and only that one')
ps4.run(']DT' + TYPED, SIM_TEXT='10.0.0.9:80')
check(saved_hosts()[1] == (b'My PC', b'10.0.0.9', b'80') and saved_hosts()[0] == start[0], 'Changes the address of a host that is not in use')
ps4.run(']DS' + TYPED, SIM_TEXT='   ')
check(saved_hosts()[1][0] == b'My PC', 'A host cannot lose its name')
ps4.run(']DX!'); check(b'selected=2' in ps4.get(SETTINGS), 'X chooses the host to use')
out = ps4.run(']DDDX' + TYPED + '!', SIM_TEXT='Friend')
check(saved_hosts()[4][0] == b'Friend' and len(saved_hosts()) == 5 and b'selected=2' in ps4.get(SETTINGS), 'Adds a host and asks for its name')
ps4.run(']P!DP'); check(len(saved_hosts()) == 5, 'One press of Options deletes nothing')
ps4.run(']UPP!'); check([h[0] for h in saved_hosts()] == [b'My PC', b'Host 3', b'Host 4', b'Friend'] and b'selected=1' in ps4.get(SETTINGS), 'Deleting another host keeps the one in use')
ps4.run(']PP' * 1 + 'PPPPPPPP!'); check(len(saved_hosts()) == 1 and b'selected=1' in ps4.get(SETTINGS), 'The last host always stays')
ps4.run(']UX' + TYPED + ('DX' + TYPED) * 2); check([h[0] for h in saved_hosts()][1:] == [b'Host 1', b'Host 2', b'Host 3'], 'New hosts get a free name when none is typed')
ps4.run(']UX' + TYPED + ('DX' + TYPED) * 16 + '!'); check(len(saved_hosts()) == 16, 'Stops at 16 hosts')
ps4.run('D' + 'X' + TYPED + ']UUUU!'); check(len(saved_hosts()) == 16, 'A full list still loads')
ps4 = Console('digits', [RETAIL])
ps4.run('RX' + 'R' * 7 + 'U' + 'X' + '!', SIM_KEYBOARD='0')
check(b'address=192.168.11.2' in ps4.get(SETTINGS), 'Digit editing still works if the keyboard is unavailable')
ps4.run('DX' + '.....' + '!', SIM_NET='0')
check(Console('empty', []).run('X' + 'RRRXDX!') == '', 'Nothing installed: no crash')
print('FAILED' if failures else 'All passed')
sys.exit(failures != 0)
