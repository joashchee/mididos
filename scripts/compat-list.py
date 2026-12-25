"""docs/COMPATIBILITY.md from compat/*.tsv. With --check it only says whether the rows are well formed and the document is up to date."""
import collections, csv, os, re, sys
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
read = lambda n: list(csv.DictReader(open(f'compat/{n}.tsv', encoding='utf-8'), delimiter='\t'))
P, S, W = read('programs'), read('survey'), read('wanted')
words = {'works': 'Works', 'partly': 'Partly', 'opens': 'Opens', 'fails': 'Fails'}
for p in P:
    if p['result'] not in words or p['where'] not in ('Mac', 'iPhone 15') or not p['tried'] or not p['not_tried'] or not re.fullmatch(r'\d{4}-\d\d-\d\d', p['date']) or not re.fullmatch(r'([0-9a-f]{64})?', p['sha256']): sys.exit(f"compat-list: {p['program']}: a field is missing or not allowed")
o = ['# DOS programs tried with MIDIDOS for iPhone and iPad', '',
     '**This is not a promise:** it says what was tried, where, and what was not. "Mac" means the same engine in a test runner on a computer, where nobody listened.',
     'Programs are not provided; bring your own copy. This list is for the iPhone and iPad edition only: the other editions have another engine and a list of their own.', '',
     '*Works*: everything that was tried did. *Opens*: its screen came up and no more was tried.', '']
groups = collections.OrderedDict([('MIDI and sequencers', r'MIDI|SysEx|karaoke'), ('Trackers and other music programs', r'tracker|module|piano|chord|AdLib|synth'), ('Games', r'game'), ('Tools', r'.')]); done = set()
for g, pattern in groups.items():
    rows = [p for p in P if p['program'] not in done and re.search(pattern, p['kind'])]; done |= {p['program'] for p in rows}
    o += [f'## {g}', '', '| Program | Result | Where | What was tried | Not tried | Settings and notes |', '|---|---|---|---|---|---|']
    o += [f"| **{p['program']}** {p['version']} | {words[p['result']]} | {p['where']} | {p['tried']} | {p['not_tried']} | {'; '.join(x for x in (p['settings'] if p['settings'] != 'none' else '', p['notes']) if x) or 'none needed'} |" for p in rows] + ['']
n = collections.Counter(s['result'] for s in S)
o += ['## A whole archive, each program for six seconds', '', f"The main program of {len(S)} packages from Simtel's MS-DOS archive (music, sound, mouse, VGA, memory, system information, multimedia) was started on a computer with two keys",
      f"pressed: **{n['screen']} showed a screen or a message, {n['sound']} were heard, {n['nothing seen']} showed nothing** (some are not meant to) **and {n['stopped by an error']} were stopped by an error.** Many were not used further, so a name here says only that much.", '']
for k, t in (('sound', 'Heard'), ('nothing seen', 'Nothing seen'), ('stopped by an error', 'Stopped by an error')): o += [f"- **{t}:** " + ', '.join(sorted(f"{s['program']} ({s['zip']})" for s in S if s['result'] == k))]
o += ['- The rest is in `compat/survey.tsv`.', '', '## Not tried yet', '', 'What many people will want, and what each needs. Nobody has run these here: reports are welcome.', '', '| Programs | Kind | Needs |', '|---|---|---|']
o += [f"| {w['programs']} | {w['kind']} | {w['needs']} |" for w in W]
t = '\n'.join(o) + '\n'
if '--check' in sys.argv:
    if open('docs/COMPATIBILITY.md', encoding='utf-8').read() != t: sys.exit('compat-list: docs/COMPATIBILITY.md is not up to date')
else: open('docs/COMPATIBILITY.md', 'w', encoding='utf-8').write(t)
print(len(P), 'programs,', len(S), 'in the survey,', len(W), 'wanted')
