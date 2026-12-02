"""Generates Source/Presets.cpp — 3 years x (00 INIT + 01..99) original patterns.

Every pattern is written from genre templates (kick / snare / hat / percussion / fill figures in the
style of each scene that made the Linn famous) and combined so each preset is unique. No pattern is a
transcription of a specific record. Grid: 32 steps per bar (1/32), 2 bars.
Step chars: '.' off, 'a' soft, 'b' medium, 'c' loud.  HIHAT: a/b/c closed, 'p' open soft, 'o' open loud.
RIDE/CRASH on 1984: 'd' = second cymbal (hard hit).
"""
import random, hashlib, json, os

V = ['BASS', 'SNARE', 'SIDESTICK', 'HIHAT', 'TOMHI', 'TOMMID', 'TOMLO', 'RIDE', 'CRASH', 'CABASA', 'TAMB',
     'CONGAHI', 'CONGALO', 'COWBELL', 'CLAPS', 'CLICK']
STEPS = 64

def g16(s, ch='c', soft='a', med='b'):
    """16-char figure ('x' loud, 'o' med, '-' soft, '.' off; for hats 'O' open loud, 'P' open soft) -> 32 grid"""
    out = []
    for c in s:
        m = {'x': ch, 'o': med, '-': soft, 'O': 'o', 'P': 'p', '.': '.'}[c]
        out += [m, '.']
    return out

def bar(*figs):
    return [c for f in figs for c in f]

# ------------------------------------------------------------------ figure banks (16ths, one bar)
K = {  # kick figures
    'four':      'x...x...x...x...', 'four_push': 'x...x...x...x..o', 'four_skip': 'x...x...x..ox...',
    'rock':      'x.......x.x.....', 'rock2':     'x......xx.......', 'pop8':      'x...o...x.o.....',
    'funk1':     'x..o..x...x..o..', 'funk2':     'x.x...x..o.x....', 'funk3':     'x..x..o...x.....',
    'mpls':      'x...o.x...x..x..', 'mpls2':     'x..o...x..x.o...', 'boogie':    'x...x..ox...x..o',
    'electro':   'x.....x...x.....', 'electro2':  'x.....x..x..x...', 'electro3':  'x..x..x...x..x..',
    'hiphop':    'x......x..x.....', 'hiphop2':   'x.x.......x..x..', 'hiphop3':   'x......xx..x....',
    'free':      'x..x..x...x.....', 'free2':     'x..x...xx.x.....', 'free3':     'x..x..x.x..x....',
    'newjack':   'x..o..x...x..o.x', 'newjack2':  'x.....xx..x..o..', 'ballad':    'x.......x.......',
    'half':      'x...........x...', 'miami':     'x.......x..x..x.', 'miami2':    'x..x....x..x....',
    'disco':     'x...x...x...x...', 'ebm':       'x.x.x.x.x.x.x.x.', 'ebm2':      'x...x.x.x...x.x.',
    'techno':    'x...x...x...x.o.', 'techno2':   'x...x..ox...x...', 'house_bnc': 'x...x...x...x.-.',
    'latin':     'x..o..x.x..o..x.', 'shuffle':   'x.....x.x.....x.', 'slowjam':   'x......o..x.....',
}
S = {  # snare / backbeat figures
    'back':     '....x.......x...', 'back_gh':  '....x..-....x.-.', 'back_gh2': '..-.x.......x..-',
    'back_lt':  '....x.......x..o', 'half':     '........x.......', 'funk':     '....x..o.o..x...',
    'funk2':    '.-..x..-.-..x.-.', 'mpls':     '....x.......x.o.', 'electro':  '....x.......x...',
    'hiphop':   '....x.......x..o', 'free':     '....x.......x.x.', 'newjack':  '....x..o....x...',
    'disco':    '....x.......x...', 'roll':     '....x.......xoxo', 'none':     '................',
    'two_only': '....x...........', 'ebm':      '....x.......x...', 'rush':     '....x...o...x..o',
}
H = {  # hat figures (O = open)
    '8th':     'x.o.x.o.x.o.x.o.', '8th_acc':  'x.-.o.-.x.-.o.-.', '16th':   'xooxxooxxooxxoox',
    '16th_s':  'x-o-x-o-x-o-x-o-', 'off_open': '..O...O...O...O.', 'off_8':  'x.O.x.O.x.O.x.O.',
    'disco':   'x.O.x.O.x.O.x.O.', 'funk16':   'xo-oxo-oxo-oxoOo', 'mpls':   'x-o-x-oPx-o-x-oO',
    'electro': 'x.x.x.x.x.x.x.x.', 'hiphop':   'x.o.x.o.x.o.x.oO', 'qtr':    'x...x...x...x...',
    'free':    'xoxoxoxoxoxoxoxo', 'newjack':  'x-ox-ox-x-ox-oxO', 'house':  '..O...O...O...O.',
    'house16': '-.O--.O--.O--.O-', 'techno':   'oxoxoxoxoxoxoxox', 'ballad': 'x.-.o.-.x.-.o.-.',
    'none':    '................', 'shuffle':  'x..o.x..o.x..o.x',
}
PERC = {  # (voice, figure)
    'clap_back':   ('CLAPS', '....x.......x...'), 'clap_lt':   ('CLAPS', '....x.......x..o'),
    'clap_free':   ('CLAPS', '....x.......x.x.'), 'clap_off':  ('CLAPS', '..x...x...x...x.'),
    'cow_elec':    ('COWBELL', 'x..x..x...x.x...'), 'cow_funk': ('COWBELL', '..x...x...x..x..'),
    'cow_hh':      ('COWBELL', 'x.....x.....x...'), 'cow_tech': ('COWBELL', '...x.....x....x.'),
    'cab16':       ('CABASA', 'oxoxoxoxoxoxoxox'), 'cab8':      ('CABASA', '..x...x...x...x.'),
    'cab_shk':     ('CABASA', '-x-x-x-x-x-x-x-x'), 'tamb_back': ('TAMB', '....x.......x...'),
    'tamb16':      ('TAMB', 'o-o-o-o-o-o-o-oo'), 'tamb_off':  ('TAMB', '..x...x...x...x.'),
    'conga_a':     ('CONGAHI', '..x..x....x.x...'), 'conga_b':   ('CONGALO', 'x.....x..x....x.'),
    'conga_c':     ('CONGAHI', '...x..x.x.....x.'), 'conga_d':   ('CONGALO', '.x....x....x..x.'),
    'stick_back':  ('SIDESTICK', '....x.......x...'), 'stick_lat': ('SIDESTICK', 'x..x...x..x...x.'),
    'stick_off':   ('SIDESTICK', '..x..x..x..x..x.'), 'ride8':     ('RIDE', 'x.o.x.o.x.o.x.o.'),
    'ride_qtr':    ('RIDE', 'x...x...x...x...'), 'ride_bell': ('RIDE', '..x...x...x...x.'),
    'tom_elec':    ('TOMLO', '......x.....x...'), 'tom_syn':   ('TOMHI', '..x.......x.....'),
}
FILLS = {  # second-bar endings: last 8 sixteenths, per voice
    'toms_down':  {'TOMHI': 'xx......', 'TOMMID': '..xx....', 'TOMLO': '....xx..', 'SNARE': '......xx'},
    'toms_roll':  {'TOMHI': 'x.x.....', 'TOMMID': '....x.x.', 'TOMLO': '.x.x.x.x'},
    'snare_roll': {'SNARE': '....oxox'},
    'snare_32':   {'SNARE': '......32'},   # 32nd-note roll marker
    'clap_roll':  {'CLAPS': '....xxxx'},
    'tom_flam':   {'TOMLO': 'x...x...', 'TOMHI': '..x...x.'},
    'open_hat':   {'HIHAT': '......O.'},
    'conga_run':  {'CONGAHI': 'x.x.x...', 'CONGALO': '.x.x.x.x'},
    'none':       {},
    'electro_tom': {'TOMLO': 'x..x..x.', 'TOMMID': '......x.'},
    'cow_break':  {'COWBELL': 'x.x.x.x.', 'BASS': 'x..x....'},
}

# ------------------------------------------------------------------ genre recipes
#  bpm range, swing choices (0=A straight..5=F), kick, snare, hats, perc options, fills, tuning bias, crash on 1
G = {
    'FUNK':       dict(bpm=(96, 112), sw=[1, 2], k=['funk1', 'funk2', 'funk3'], s=['funk', 'funk2', 'back_gh'], h=['funk16', '16th', '16th_s'], p=['cow_funk', 'tamb_back', 'conga_a', 'clap_back'], f=['toms_down', 'snare_roll', 'open_hat']),
    'MPLS FUNK':  dict(bpm=(100, 122), sw=[0, 1, 2], k=['mpls', 'mpls2', 'funk1'], s=['mpls', 'back', 'back_lt'], h=['mpls', '16th', 'funk16'], p=['clap_back', 'clap_lt', 'tamb_back', 'cab8'], f=['toms_down', 'tom_flam', 'clap_roll']),
    'SYNTH POP':  dict(bpm=(112, 132), sw=[0], k=['pop8', 'rock', 'four'], s=['back', 'back_lt'], h=['8th', '16th_s', '8th_acc'], p=['clap_back', 'tom_syn', 'tamb_back'], f=['toms_down', 'toms_roll', 'snare_roll']),
    'NEW WAVE':   dict(bpm=(120, 148), sw=[0], k=['rock', 'rock2', 'pop8', 'four'], s=['back', 'rush'], h=['8th', '16th', 'qtr'], p=['tamb16', 'cab8', 'stick_off'], f=['toms_down', 'snare_roll', 'toms_roll']),
    'ELECTRO':    dict(bpm=(112, 128), sw=[0, 1], k=['electro', 'electro2', 'electro3'], s=['electro', 'back'], h=['electro', '16th', 'hiphop'], p=['cow_elec', 'clap_back', 'tom_elec', 'conga_c'], f=['electro_tom', 'clap_roll', 'cow_break']),
    'HIP HOP':    dict(bpm=(92, 108), sw=[1, 2, 3], k=['hiphop', 'hiphop2', 'hiphop3'], s=['hiphop', 'back', 'back_gh2'], h=['hiphop', '8th', '16th_s'], p=['clap_back', 'cow_hh', 'stick_back'], f=['snare_roll', 'open_hat', 'cow_break']),
    'ITALO':      dict(bpm=(116, 128), sw=[0], k=['four', 'four_push'], s=['disco', 'none'], h=['off_open', 'disco', 'off_8'], p=['clap_back', 'tamb16', 'cab16', 'tom_syn'], f=['toms_down', 'clap_roll', 'toms_roll']),
    'HI-NRG':     dict(bpm=(126, 136), sw=[0], k=['four', 'four_skip'], s=['back', 'disco'], h=['off_open', 'off_8', '16th'], p=['clap_back', 'tamb16', 'tom_syn'], f=['toms_roll', 'snare_32', 'clap_roll']),
    'DISCO':      dict(bpm=(112, 124), sw=[0, 1], k=['disco', 'four'], s=['back', 'back_gh'], h=['disco', 'off_open'], p=['tamb16', 'conga_a', 'conga_b', 'cab16', 'clap_back'], f=['toms_down', 'conga_run', 'open_hat']),
    'BOOGIE':     dict(bpm=(104, 118), sw=[1, 2], k=['boogie', 'funk3'], s=['back_gh', 'funk'], h=['16th_s', 'funk16'], p=['clap_back', 'cab8', 'cow_funk'], f=['toms_down', 'snare_roll', 'clap_roll']),
    'FREESTYLE':  dict(bpm=(112, 124), sw=[0, 1], k=['free', 'free2', 'free3'], s=['free', 'back'], h=['free', '16th', 'off_8'], p=['clap_free', 'cow_elec', 'tom_syn', 'tamb_back'], f=['toms_roll', 'clap_roll', 'electro_tom']),
    'EBM':        dict(bpm=(118, 130), sw=[0], k=['ebm', 'ebm2', 'four'], s=['ebm', 'back'], h=['8th', 'qtr', 'electro'], p=['clap_back', 'tom_elec', 'cow_tech'], f=['snare_32', 'toms_down', 'none']),
    'COLD WAVE':  dict(bpm=(126, 150), sw=[0], k=['rock', 'four', 'half'], s=['back', 'two_only'], h=['8th', 'qtr', '16th_s'], p=['tamb_back', 'tom_syn', 'stick_off'], f=['toms_roll', 'none', 'snare_roll']),
    'R&B':        dict(bpm=(80, 96), sw=[1, 2, 3], k=['slowjam', 'funk3', 'hiphop'], s=['back', 'back_gh2'], h=['16th_s', '8th_acc'], p=['stick_back', 'cab_shk', 'clap_back', 'tamb_back'], f=['toms_down', 'open_hat', 'snare_roll']),
    'SOUL':       dict(bpm=(88, 104), sw=[1, 2], k=['funk3', 'slowjam', 'boogie'], s=['back_gh', 'back'], h=['16th_s', '8th_acc'], p=['tamb_back', 'conga_a', 'cab8'], f=['toms_down', 'snare_roll']),
    'BALLAD':     dict(bpm=(66, 82), sw=[0, 1], k=['ballad', 'half', 'slowjam'], s=['back', 'two_only'], h=['ballad', '8th_acc'], p=['stick_back', 'cab_shk', 'ride_bell'], f=['toms_down', 'none']),
    'POP ROCK':   dict(bpm=(112, 132), sw=[0], k=['rock', 'rock2', 'pop8'], s=['back', 'back_lt'], h=['8th', '8th_acc'], p=['tamb_back', 'ride8', 'clap_back'], f=['toms_down', 'toms_roll', 'snare_roll']),
    'LATIN POP':  dict(bpm=(100, 118), sw=[0, 1], k=['latin', 'funk2'], s=['back', 'none'], h=['16th_s', '8th'], p=['conga_a', 'conga_b', 'stick_lat', 'cow_funk', 'cab16'], f=['conga_run', 'toms_down']),
    'POST PUNK':  dict(bpm=(130, 160), sw=[0], k=['rock', 'four', 'rock2'], s=['back', 'rush'], h=['8th', '16th', 'qtr'], p=['tamb_back', 'stick_off', 'ride_qtr'], f=['toms_roll', 'snare_roll']),
    'HOUSE':      dict(bpm=(118, 126), sw=[0, 1], k=['four', 'house_bnc'], s=['none', 'two_only'], h=['house', 'house16', 'off_open'], p=['clap_back', 'cab16', 'conga_c', 'conga_d', 'tamb_off', 'ride_bell'], f=['clap_roll', 'conga_run', 'open_hat', 'none']),
    'DEEP HOUSE': dict(bpm=(114, 122), sw=[1, 2], k=['four', 'house_bnc'], s=['none'], h=['house', 'house16'], p=['clap_back', 'cab_shk', 'conga_a', 'stick_lat', 'tamb_off'], f=['conga_run', 'none', 'open_hat']),
    'ACID':       dict(bpm=(120, 128), sw=[0], k=['four', 'four_push'], s=['none', 'two_only'], h=['house16', 'techno', 'off_open'], p=['clap_back', 'cow_tech', 'cab16'], f=['clap_roll', 'none', 'snare_32']),
    'TECHNO':     dict(bpm=(122, 132), sw=[0], k=['techno', 'techno2', 'four'], s=['none', 'two_only'], h=['techno', 'off_open', 'house16'], p=['clap_back', 'cow_tech', 'tamb_off', 'ride_bell', 'stick_off'], f=['none', 'clap_roll', 'electro_tom']),
    'NEW JACK':   dict(bpm=(98, 112), sw=[3, 4], k=['newjack', 'newjack2'], s=['newjack', 'back_gh'], h=['newjack', 'shuffle'], p=['clap_back', 'stick_back', 'tamb_back'], f=['snare_roll', 'clap_roll', 'toms_down']),
    'MIAMI BASS': dict(bpm=(126, 140), sw=[0, 1], k=['miami', 'miami2'], s=['back', 'electro'], h=['16th', 'electro'], p=['clap_back', 'cow_elec', 'tom_elec'], f=['electro_tom', 'clap_roll']),
    'DANCE POP':  dict(bpm=(116, 128), sw=[0], k=['four', 'four_skip', 'free'], s=['back', 'free'], h=['off_8', '16th', 'disco'], p=['clap_back', 'tamb16', 'tom_syn'], f=['toms_roll', 'clap_roll']),
    'SHUFFLE':    dict(bpm=(96, 116), sw=[4, 5], k=['shuffle', 'funk3'], s=['back', 'back_gh'], h=['shuffle', '8th'], p=['tamb_back', 'ride8'], f=['toms_down', 'snare_roll']),
}
YEAR_GENRES = {   # (genre, count) — weighted to 80s / electronic / house / techno
    1980: [('FUNK', 12), ('BOOGIE', 10), ('DISCO', 10), ('SYNTH POP', 10), ('NEW WAVE', 10), ('MPLS FUNK', 8),
           ('HI-NRG', 7), ('ELECTRO', 6), ('SOUL', 6), ('R&B', 5), ('POST PUNK', 5), ('POP ROCK', 4),
           ('BALLAD', 3), ('LATIN POP', 3)],
    1982: [('MPLS FUNK', 12), ('SYNTH POP', 12), ('ELECTRO', 12), ('HIP HOP', 9), ('ITALO', 10), ('FREESTYLE', 8),
           ('NEW WAVE', 7), ('HI-NRG', 6), ('EBM', 6), ('COLD WAVE', 4), ('BOOGIE', 4), ('POP ROCK', 4),
           ('R&B', 3), ('BALLAD', 2)],
    1984: [('HOUSE', 14), ('TECHNO', 12), ('ACID', 7), ('DEEP HOUSE', 7), ('SYNTH POP', 9), ('FREESTYLE', 8),
           ('NEW JACK', 8), ('ELECTRO', 7), ('MIAMI BASS', 5), ('EBM', 6), ('DANCE POP', 6), ('POP ROCK', 4),
           ('HIP HOP', 4), ('BALLAD', 2)],
}
for y, gl in YEAR_GENRES.items():
    assert sum(c for _, c in gl) == 99, (y, sum(c for _, c in gl))

# ------------------------------------------------------------------ names (original, checked against famous titles)
WORDS_A = {
    'FUNK': ['ROLLER', 'GREASE', 'SLICK', 'BOOTY', 'STRUT', 'LOWDOWN', 'BRASS', 'GOLD', 'SATIN', 'HUSTLE', 'SWAGGER', 'JUICE', 'VELVET', 'CHROME', 'SUNSET'],
    'MPLS FUNK': ['VIOLET', 'LAKE', 'NORTH', 'WINTER', 'MINNE', 'PAISLEY', 'FIRST AVE', 'LILAC', 'PLUM', 'ORCHID', 'IRIS', 'SNOWBALL', 'MAUVE'],
    'SYNTH POP': ['NEON', 'GLASS', 'CRYSTAL', 'MIRROR', 'PASTEL', 'POLAROID', 'VINYL', 'TOKYO', 'LASER', 'CHROME', 'AQUA', 'SILVER', 'PRISM', 'ATLAS'],
    'NEW WAVE':  ['SKINNY', 'ANGULAR', 'STATIC', 'CONCRETE', 'MONO', 'GRAPHIC', 'PLASTIC', 'NERVOUS', 'BRUTAL', 'SIGNAL', 'PIXEL', 'MODERN'],
    'ELECTRO':   ['ORBIT', 'ROBOT', 'BREAK', 'CIRCUIT', 'POPLOCK', 'BOOMBOX', 'SATELLITE', 'VECTOR', 'DIGIT', 'GRID', 'TURBO', 'COSMO'],
    'HIP HOP':   ['BRONX', 'BLOCK', 'CYPHER', 'STOOP', 'SUBWAY', 'CRATE', 'BOOMBAP', 'CARDBOARD', 'CORNER', 'PARK JAM', 'MIC CHECK'],
    'ITALO':     ['RIVIERA', 'MILANO', 'ADRIA', 'COMO', 'TORINO', 'LIDO', 'AMALFI', 'VERONA', 'CAPRI', 'MONZA', 'PALERMO'],
    'HI-NRG':    ['HEAT', 'PULSE', 'SPARK', 'VOLTAGE', 'RUSH', 'FEVER', 'ZOOM', 'BLAZE', 'TURBO', 'STROBE'],
    'DISCO':     ['MIRRORBALL', 'STUDIO', 'GLITTER', 'SEQUIN', 'SATIN', 'PLATFORM', 'RINK', 'BOULEVARD', 'BALLROOM', 'LUREX'],
    'BOOGIE':    ['WEEKEND', 'COOL', 'SMOOTH', 'BOARDWALK', 'SKATE', 'PICNIC', 'BLOCK', 'SUNDOWN', 'PATIO', 'POOLSIDE'],
    'FREESTYLE': ['LATIN', 'BRONX', 'HEARTBEAT', 'SPANISH', 'MIAMI', 'QUEENS', 'CANDY', 'LOVERS', 'NEON', 'TEARS'],
    'EBM':       ['STEEL', 'IRON', 'BODY', 'MACHINE', 'FACTORY', 'RIVET', 'HAMMER', 'ANVIL', 'FORGE', 'GEAR'],
    'COLD WAVE': ['GREY', 'FROST', 'NORDIC', 'FOG', 'RAIN', 'MOONLESS', 'PALE', 'SILENT', 'ASH'],
    'R&B':       ['SILK', 'CANDLE', 'MIDNIGHT', 'HONEY', 'VELOUR', 'LATE', 'SLOW', 'WARM', 'SOFT'],
    'SOUL':      ['SUNDAY', 'GOSPEL', 'HOMETOWN', 'PORCH', 'BLUE', 'GOLDEN', 'MEMPHIS', 'DEEP'],
    'BALLAD':    ['STARLIGHT', 'EMBER', 'HORIZON', 'OCEAN', 'LANTERN', 'DISTANT', 'QUIET', 'WIDE'],
    'POP ROCK':  ['ARENA', 'HIGHWAY', 'STADIUM', 'ANTHEM', 'THUNDER', 'OPEN ROAD', 'BIG HAIR', 'RADIO'],
    'LATIN POP': ['CABANA', 'HAVANA', 'MAMBO', 'CANTINA', 'PLAYA', 'TROPIC', 'SALSA', 'MANGO'],
    'POST PUNK': ['BUNKER', 'SHADOW', 'TOWER', 'BLEAK', 'RAZOR', 'CELLAR', 'DOCKS', 'RUST'],
    'HOUSE':     ['WAREHOUSE', 'JACKIN', 'CHI TOWN', 'LOFT', 'BASEMENT', 'SOUTHSIDE', 'GARAGE', 'PIANO', 'STEP', 'TRAX', 'BOX', 'MUSIC BOX', 'DUSK', 'SUNRISE'],
    'DEEP HOUSE':['MOOD', 'SOUL', 'DEEP', 'LATE NITE', 'VELVET', 'INNER', 'MIDNIGHT', 'WARM', 'HAZE'],
    'ACID':      ['SQUELCH', 'ACID', 'RESONANT', 'BUBBLE', 'TWEAK', 'SMILEY', 'WOBBLE'],
    'TECHNO':    ['MOTOR', 'DETROIT', 'METRO', 'ASSEMBLY', 'FUTURE', 'TRANSIT', 'ROBOTIC', 'CYBER', 'DRONE', 'STEEL', 'BELLEVILLE', 'NIGHT'],
    'NEW JACK':  ['NEW JACK', 'HARLEM', 'SWING', 'STREET', 'FRESH', 'FLY', 'KICKS', 'HYPE'],
    'MIAMI BASS':['BASS', 'BOOTY', 'TRUNK', 'BIG BOOM', 'BEACH', 'CRUISER'],
    'DANCE POP': ['CLUB', 'GLOSS', 'HOLIDAY', 'SPOTLIGHT', 'NIGHTLIFE', 'MAGAZINE'],
    'SHUFFLE':   ['TRAIN', 'BOOGIE', 'SWAY', 'STROLL'],
}
WORDS_B = ['GROOVE', 'BEAT', 'JAM', 'STRUT', 'RIDE', 'DRIVE', 'CRUISE', 'MOTION', 'STEP', 'PULSE', 'SHUFFLE',
           'MACHINE', 'NIGHTS', 'SIGNAL', 'RHYTHM', 'TRACK', 'WALK', 'CITY', 'LIGHTS', 'SKYLINE', 'SESSION',
           'STATION', 'PARADE', 'ROLL', 'GLIDE', 'SWING', 'BOUNCE', 'TALK', 'PATROL', 'DANCE', 'KICK', 'SPIN',
           'TRAFFIC', 'WAVE', 'HEAT', 'FLOOR', 'ENGINE', 'LOOP', 'CIRCUIT', 'TIME', 'SHIFT', 'HOUR']
FAMOUS = {'PURPLE RAIN', 'PLANET ROCK', 'BILLIE JEAN', 'BLUE MONDAY', 'MIAMI VICE', 'NIGHT SHIFT', 'GOLD DIGGER',
          'SUPER FREAK', 'SLOW JAM', 'HEAT WAVE', 'DANCE FLOOR', 'CITY LIGHTS', 'NEON LIGHTS', 'STEP BY STEP',
          'SILVER MACHINE', 'BODY TALK', 'NIGHT FEVER', 'MUSIC BOX', 'FUTURE SHOCK', 'MIDNIGHT TRAIN',
          'NIGHT DRIVE', 'TIME AFTER TIME', 'BOOGIE NIGHTS', 'MOTOR CITY', 'SATIN SHEETS', 'GLASS TIGER',
          'STREET LIFE', 'SWING TIME', 'BEAT STREET', 'TRAX', 'BASS PATROL', 'BOOTY CALL', 'RADIO GA GA'}

INIT_NAME = 'INIT'

# ------------------------------------------------------------------ mix defaults
BASE_LVL = {'BASS': .82, 'SNARE': .8, 'SIDESTICK': .62, 'HIHAT': .66, 'TOMHI': .68, 'TOMMID': .68, 'TOMLO': .7,
            'RIDE': .58, 'CRASH': .6, 'CABASA': .5, 'TAMB': .52, 'CONGAHI': .6, 'CONGALO': .6, 'COWBELL': .55,
            'CLAPS': .7, 'CLICK': .55}
BASE_PAN = {'BASS': 0, 'SNARE': 0, 'SIDESTICK': .1, 'HIHAT': .3, 'TOMHI': -.45, 'TOMMID': 0, 'TOMLO': .45,
            'RIDE': .35, 'CRASH': -.35, 'CABASA': .55, 'TAMB': -.5, 'CONGAHI': -.3, 'CONGALO': .3, 'COWBELL': -.2,
            'CLAPS': 0, 'CLICK': 0}


def build(year, idx, genre, rng, used_names, used_hashes):
    g = G[genre]
    for attempt in range(400):
        kf = rng.choice(g['k']); sf = rng.choice(g['s']); hf = rng.choice(g['h'])
        nperc = rng.choice([1, 1, 2, 2, 3])
        percs = rng.sample(g['p'], min(nperc, len(g['p'])))
        fill = rng.choice(g['f'])
        bpm = rng.randint(*g['bpm']); sw = rng.choice(g['sw'])
        pat = {v: ['.'] * STEPS for v in V}
        def place(v, fig, bars=(0, 1), ch='c'):
            cells = g16(fig, ch)
            for b in bars:
                for i, c in enumerate(cells):
                    if c != '.': pat[v][b * 32 + i] = c
        place('BASS', K[kf]); place('SNARE', S[sf]); place('HIHAT', H[hf])
        snare_voice = 'SNARE'
        # some genres layer clap + snare (Minneapolis / freestyle trademark)
        for pk in percs:
            v, fig = PERC[pk]; place(v, fig)
        # bar-2 variation: shift a kick, add ghost, change hat
        v2 = rng.random()
        if v2 < 0.35:
            i = 32 + rng.choice([7, 11, 13, 15]) * 2
            pat['BASS'][i] = 'b'
        elif v2 < 0.6:
            i = 32 + rng.choice([3, 9, 14]) * 2
            if pat['SNARE'][i] == '.': pat['SNARE'][i] = 'a'
        # fill in the last half of bar 2
        for v, fig in FILLS[fill].items():
            base = 32 + 16
            if fig == '......32':
                for pos in range(56, 64):          # last 4 sixteenths as a 32nd-note roll
                    pat['SNARE'][pos] = 'c' if pos % 2 else 'b'
                    if pat['HIHAT'][pos] in 'abc': pat['HIHAT'][pos] = '.'
                continue
            for j, c in enumerate(fig):
                if c == '.': continue
                pos = base + j * 2
                ch = {'x': 'c', 'o': 'b', '-': 'a', 'O': 'o'}.get(c, 'c')
                pat[v][pos] = ch
                if v.startswith('TOM') or v == 'SNARE':
                    if pat['HIHAT'][pos] in 'abc': pat['HIHAT'][pos] = '.'
        # crash on the downbeat of bar 1 for genres that like it
        if genre in ('POP ROCK', 'SYNTH POP', 'NEW WAVE', 'HI-NRG', 'ITALO', 'DANCE POP', 'FREESTYLE', 'MPLS FUNK', 'BALLAD') and rng.random() < 0.6:
            pat['CRASH'][0] = 'c'
            if pat['HIHAT'][0] != '.': pat['HIHAT'][0] = '.'
        if year == 1984:
            for v in ('RIDE', 'CRASH'):
                for i, c in enumerate(pat[v]):
                    if c == 'c' and rng.random() < 0.3: pat[v][i] = 'd'
        # open hats choke: make sure closed doesn't sit on same step as open
        hsh = hashlib.md5(json.dumps([pat[v] for v in V]).encode()).hexdigest()
        if hsh in used_hashes: continue
        used_hashes.add(hsh)
        break
    # name
    for attempt in range(2000):
        a = rng.choice(WORDS_A[genre]); b = rng.choice(WORDS_B)
        if a.split()[-1] == b: continue
        nm = f'{a} {b}'
        if attempt > 300: nm = f'{a} {b} {rng.randint(2, 9)}'
        if len(nm) > 18 or nm in used_names or nm in FAMOUS: continue
        used_names.add(nm); break
    # mix & tuning (every preset moves the panel)
    used_voices = {v for v in V if any(c != '.' for c in pat[v])}
    lvl = {}
    for v in V:
        base = BASE_LVL[v]
        if v in used_voices: lvl[v] = min(1.0, max(0.3, base + rng.uniform(-0.1, 0.1)))
        else: lvl[v] = round(rng.uniform(0.15, 0.45), 2) if v != 'CLICK' else round(rng.uniform(0.45, 0.65), 2)
    pan = {v: max(-1, min(1, BASE_PAN[v] + rng.uniform(-0.12, 0.12))) for v in V}
    tune = [round(rng.uniform(-3, 3) * 2) / 2 for _ in range(6)]   # snare, tom hi/mid/lo, conga hi/lo (semitones)
    if genre in ('ELECTRO', 'MIAMI BASS', 'EBM', 'TECHNO'): tune[0] -= 1.5
    if genre in ('BALLAD', 'R&B'): tune = [t - 1 for t in tune]
    hh = round(rng.uniform(0.2, 0.7) if genre not in ('HOUSE', 'TECHNO', 'ACID') else rng.uniform(0.35, 0.8), 2)
    quant = 2 if sw == 0 else 3   # 1/16 straight, 1/16T for swung grooves
    if genre in ('BALLAD',): quant = 0
    if any(c != '.' for c in pat['SNARE'][48 + 24:64]) and fill == 'snare_32': quant = 4
    vol = round(rng.uniform(0.72, 0.86), 2)
    return dict(name=nm, genre=genre, bpm=bpm, swing=sw, quant=quant, tune=tune, hh=hh, vol=vol,
                lvl=[round(lvl[v], 3) for v in V], pan=[round(pan[v], 3) for v in V],
                pat=''.join(''.join(pat[v]) for v in V))


def init_preset(year):
    return dict(name=INIT_NAME, genre='', bpm=120, swing=0, quant=2, tune=[0] * 6, hh=0.5, vol=0.8,
                lvl=[0.7] * 15 + [0.55], pan=[0.0] * 16, pat='.' * (STEPS * 16))


def main():
    out = {}
    used_names, used_hashes = set(), set()
    for year, gl in YEAR_GENRES.items():
        rng = random.Random(year * 31 + 7)
        order = [g for g, c in gl for _ in range(c)]
        rng.shuffle(order)
        # put a signature preset at 01 for each year
        sig = {1980: 'FUNK', 1982: 'MPLS FUNK', 1984: 'HOUSE'}[year]
        order.remove(sig); order.insert(0, sig)
        presets = [init_preset(year)]
        for i, genre in enumerate(order):
            presets.append(build(year, i + 1, genre, rng, used_names, used_hashes))
        out[year] = presets
    # write C++
    lines = ['// Generated by tools/gen_presets.py — do not edit by hand', '#include "Presets.h"', '', 'namespace kd {',
             'const PresetData kPresets[3][100] = {']
    def cstr(s): return '"' + s.replace('"', '\\"') + '"'
    for year in (1980, 1982, 1984):
        lines.append('{')
        for p in out[year]:
            lines.append('  {%s, %s, %d, %d, %d, {%s}, %.2ff, %.2ff, {%s}, {%s},\n   %s},' % (
                cstr(p['name']), cstr(p['genre']), p['bpm'], p['swing'], p['quant'],
                ', '.join('%.1ff' % t for t in p['tune']), p['hh'], p['vol'],
                ', '.join('%.3ff' % v for v in p['lvl']), ', '.join('%.3ff' % v for v in p['pan']), cstr(p['pat'])))
        lines.append('},')
    lines += ['};', '}  // namespace kd', '']
    open(os.path.join(os.path.dirname(__file__), '..', 'Source', 'Presets.cpp'), 'w').write('\n'.join(lines))
    json.dump({y: [(p['name'], p['genre'], p['bpm']) for p in out[y]] for y in out},
              open('/tmp/preset_list.json', 'w'), indent=0)
    print('presets:', sum(len(v) for v in out.values()), 'unique patterns:', len(used_hashes), 'unique names:', len(used_names))


if __name__ == '__main__':
    main()
