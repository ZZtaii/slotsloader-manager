r"""fluffy_mods_test.py: the Installed page's "Fluffy Mod Manager" category, offline, on a made-up game folder and Fluffy folder:
Replace only written to costume_mods\settings.ini (its line alone), an outfit's own show= kept while it is on, and nothing of
Fluffy's folder ever removed.   python -I fluffy_mods_test.py --exe <SF6_OVERDRIVE_Manager.exe> --work C:\t\<folder>"""
import argparse, os, shutil, subprocess, sys, zipfile
ap = argparse.ArgumentParser(); ap.add_argument('--exe', required=True); ap.add_argument('--work', required=True); a = ap.parse_args(); a.exe = os.path.abspath(a.exe)
W = os.path.abspath(a.work)
assert W.lower().startswith('c:\\t\\') and len(W) > 6, W
W = os.path.join(W, 'fluffy_mods'); shutil.rmtree(W, ignore_errors=True)
G, F = os.path.join(W, 'game'), os.path.join(W, 'FluffyModManager')
MODS, CM, DATA = os.path.join(F, 'Games', 'SF6', 'Mods'), os.path.join(G, 'reframework', 'costume_mods'), os.path.join(G, 'reframework', 'data', 'SF6_Costumes_Data')
for d in (os.path.join(CM, 'Mai'), DATA, MODS): os.makedirs(d)
open(os.path.join(G, 'StreetFighter6.exe'), 'wb').write(b'MZ'); open(os.path.join(G, 're_chunk_000.pak'), 'wb').write(b'KPKA')
for p in (os.path.join(MODS, 'Suit.zip'), os.path.join(MODS, 'Classic.zip'), os.path.join(CM, 'Mai', 'Suit.zip')):
    with zipfile.ZipFile(p, 'w') as z: z.writestr('natives/stm/product/model/esf/esf028/a.mesh.1', 'x')
open(os.path.join(DATA, 'fluffy_location.txt'), 'w').write(F)
SLOTS, SET = os.path.join(CM, 'costume_slots.ini'), os.path.join(CM, 'settings.ini')
open(SLOTS, 'w', newline='').write('; header\r\n' + ''.join('\r\n; %s\r\n[%s]\r\nfighter=%s\r\noutfit=%s\r\nshow=%s\r\n' % x for x in (
    ('Ken / Fluffy Mod Manager/Classic.zip', 'esf010/aa/0', 'Ken', 'Classic', 'yes'), ('Mai / Suit.zip', 'esf028/bb/0', 'Mai', 'Suit', 'yes'),
    ('Mai / Fluffy Mod Manager/Suit.zip (costume_mods_nsfw)', 'esf028/cc/0', 'Mai', 'Suit C1', 'no'))))
OLD = b'; SF6-SlotsLoader settings\r\nFluffyModManager=\r\n'; open(SET, 'wb').write(OLD)
bad = 0
def check(what, ok):
    global bad; bad += not ok; print('  %s  %s' % ('ok  ' if ok else 'FAIL', what))
def run(*demo):
    png = os.path.join(W, 'shot.png')
    r = subprocess.run([a.exe, '--shot', png, '--game', G, '--running', '0', '--page', 'installed', '--category', '9', '--inst-demo', ','.join(demo)],
                       env=dict(os.environ, SF6_MODSORTER_SETTINGS=W), timeout=60)
    check('picture written (%s)' % ' '.join(demo), r.returncode == 0 and os.path.isfile(png))
rd = lambda p: open(p, 'rb').read()
s0 = rd(SLOTS)
run('fluffy:1'); check('Replace only On: its line added, the rest of settings.ini as it was', rd(SET).startswith(OLD) and rd(SET).endswith(b'\r\nFluffyReplaceOnly=yes\r\n'))
run('toggle:0;0'); check('an outfit clicked while it is On: costume_slots.ini untouched', rd(SLOTS) == s0)
run('cursor:0', 'removed:0;1'); check("a removal asked: Fluffy's mods stay", sorted(os.listdir(MODS)) == ['Classic.zip', 'Suit.zip'])
run('fluffy:1'); check('Off: its value alone changes', rd(SET).endswith(b'\r\nFluffyReplaceOnly=no\r\n'))
run('toggle:0;0'); check("Off: the clicked outfit's show= alone changes", rd(SLOTS) == s0.replace(b'outfit=Classic\r\nshow=yes', b'outfit=Classic\r\nshow=no'))
print('ALL PASSED' if not bad else '%d FAILED' % bad); sys.exit(bad != 0)
