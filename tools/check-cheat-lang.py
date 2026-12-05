# Checks Lang\Cheats\<code>\<game>.json against Lang\Cheats\en\<game>.json: every English text translated, no extra
# keys, nothing empty, the same {0} placeholders and line breaks. Quick check for translators; LangTests does the same.
#   python tools\check-cheat-lang.py "Skyrim Special Edition" [more games...]   (no game: every English list)
import json, os, re, sys
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'src', 'TrainerApp', 'Lang', 'Cheats')
codes = ['de', 'es', 'fr', 'it', 'pl', 'pt-BR', 'ru', 'tr', 'ja', 'ko', 'zh-Hans']
games = sys.argv[1:] or [f[:-5] for f in os.listdir(os.path.join(root, 'en'))]
holes = lambda s: sorted(re.findall(r'\{\d\}', s)) + ['\n'] * s.count('\n')
bad = 0
for g in games:
    en = json.load(open(os.path.join(root, 'en', g + '.json'), encoding='utf-8'))
    for c in codes:
        p = os.path.join(root, c, g + '.json')
        if not os.path.exists(p): print(f'{c}/{g}: missing'); bad += 1; continue
        m = json.load(open(p, encoding='utf-8'))
        probs = [f'misses: {k!r}' for k in en if k not in m] + [f'extra: {k!r}' for k in m if k not in en] + \
                [f'empty or other placeholders: {k!r}' for k, v in m.items() if not v.strip() or holes(k) != holes(v)]
        for x in probs[:20]: print(f'{c}/{g}: {x}')
        bad += len(probs)
print('ok' if bad == 0 else f'{bad} problems')
sys.exit(1 if bad else 0)
