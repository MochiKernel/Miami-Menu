#!/usr/bin/env python3
"""peds.h: ped model names and hashes, from bizkut/OpenLeonidaLoader's table (its LeonidaMenu/src/tables/decoded.c).
Nude, sexualised and child models are left out on purpose. usage: gen_peds.py <decoded.c>"""
import os, re, sys
d = open(sys.argv[1]).read()
def arr(name):
    i = d.index(' ' + name + '['); j = d.index('=', i); return d[j + 1:d.index('};', j) + 1]
def rows(name): return [[int(x.rstrip('u'), 0) for x in re.findall(r'0x[0-9a-f]+u', m)] for m in re.findall(r'\{([^{}]*)\}', arr(name))]
body = arr('kModelText')
if '"' in body:
    text = ''.join(re.findall(r'"((?:[^"\\]|\\.)*)"', body)).encode('latin1', 'backslashreplace').decode('unicode_escape').encode('latin1')
else:
    text = bytes(int(x, 0) & 0xff for x in re.findall(r'-?(?:0x[0-9a-fA-F]+|\d+)', body))
def s(o): return text[o:text.index(b'\0', o)].decode('utf8')
models = rows('kModels')
BAD = re.compile(r'bikini|sugar ?baby|nude|nudist|naked|porn|\bsexy\b|strip ?club|lingerie|topless|\bkid\b|child', re.I)
keep = []
for c in rows('kModelCats'):
    for r in models[c[1]:c[1] + c[2]]:
        name = s(r[0])
        if not BAD.search(name) and not BAD.search(s(c[0])):
            assert '"' not in name and '\\' not in name
            keep.append((name, (r[5] << 32) | r[4], 1 if s(c[0]).startswith('Animals: Birds') else 2 if s(c[0]) == 'Main Characters' else 0))   # 1: birds crashed the game; 2: Jason and Lucia
STARTERS = ['Police Ambient VB (M)', 'Police Ambient VB (F)', 'Light Armored SWAT (M)', 'Armored SWAT (M)', 'Elite Coastguard Heavy (M)', 'Navy Combat (M)',
            'Park Ranger (M)', 'EMT (M)', 'Fire Fighter Uniform VD (M)', 'Prisoner (M)', 'Italian Mafia (M)', 'Coa Cartel (M)', 'Construction Worker (M)']
STORY = ['Cal', 'Boobie Ike', 'Brian Heder', "Dre'Quan", 'Raul', 'Phil Cassidy', 'Jimmy De Santa', 'Lucia Dad', 'President Russo', 'Hitman',
         'Swamp Witch', 'the Destroyer']
ANIMALS = ['Bengal Tiger', 'Black Panther', 'American Black Bear', 'Legendary Bear', 'Polar Bear (F)', 'American Crocodile', 'Legendary Crocodile',
           'American Alligator', 'Rottweiler', 'Wild Boar', 'Horse', 'Holstein Cattle', 'Western Chimpanzee']
at = {n: i for i, (n, h, r) in reversed(list(enumerate(keep)))}
os.chdir(os.path.dirname(os.path.abspath(__file__)))
with open('peds.h', 'w') as f:
    f.write('/* made by gen_peds.py from bizkut/OpenLeonidaLoader\'s model table */\n')
    f.write('static const struct { const char *name; uint64_t hash; int risky; } PEDS[] = {\n')
    for n, h, r in keep:
        f.write(f'    {{"{n}", {h:#018x}ull, {r}}},\n')
    f.write('};\n#define NPEDS (sizeof PEDS / sizeof PEDS[0])\n')
    for var, names in (('PED_PEOPLE', STARTERS), ('PED_STORY', STORY), ('PED_ANIMALS', ANIMALS)):
        f.write(f'static const int {var}[] = {{ ' + ', '.join(str(at[n]) for n in names) + ' };\n')
print(len(keep), 'models,', len(models) - len(keep), 'left out')
