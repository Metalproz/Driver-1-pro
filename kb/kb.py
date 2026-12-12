#!/usr/bin/env python3
"""Project knowledge database (C841): facts only, one JSON object per line in facts.jsonl (UTF-8, no BOM).

  python kb.py search TEXT... [--crow C841] [--lane 356] [--kind build] [--switch CHI_C634] [-n 15] [--long]
  python kb.py lane 279                 every fact of lane #279 (oldest first)
  python kb.py show ID [ID...]          full fact(s); an ID prefix works when it is unique
  python kb.py stats                    counts by kind / lane / C-row, deleted MB
  python kb.py check                    schema + duplicate ids / titles / texts (exit 1 on errors)
  python kb.py add --kind K --title T --text X [--lane 356] [--crow C841 ...] [--switch S ...] [--hash H ...]
                   [--ref R ...] [--num key=value ...] [--deleted PATH=SIZE_MB ...] [--date YYYY-MM-DD] [--id ID]

Fact fields: id, date, kind (build|level|experiment|measure|decision|finding|tool), lane ('#NNN' or a chat name, may be ''),
crows [C-row ids], title, text, numbers {}, hashes [exe md5[:8] etc.], switches [CHI_* / PSX_* ...],
deleted [{path, size_mb, when}] (when = date the item was removed, null while only proposed), refs [where the full story lives].
Python API: import kb; kb.load(); kb.upsert(list_of_facts) (replaces facts with the same id, keeps the rest; atomic write).
"""
import argparse, collections, datetime, json, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
DB = os.environ.get('KB_FILE') or os.path.join(HERE, 'facts.jsonl')
KINDS = ('build', 'level', 'experiment', 'measure', 'decision', 'finding', 'tool')
FIELDS = ('id', 'date', 'kind', 'lane', 'crows', 'title', 'text', 'numbers', 'hashes', 'switches', 'deleted', 'refs')
LIST_FIELDS = ('crows', 'hashes', 'switches', 'deleted', 'refs')


def load(path=DB):
    facts = []
    if not os.path.exists(path):
        return facts
    with open(path, encoding='utf-8-sig') as f:
        for n, line in enumerate(f, 1):
            line = line.strip()
            if line:
                try:
                    facts.append(json.loads(line))
                except ValueError as e:
                    raise SystemExit('%s line %d: bad JSON (%s)' % (path, n, e))
    return facts


def normalize(f):
    out = {k: f.get(k) for k in FIELDS}
    for k in LIST_FIELDS:
        out[k] = list(out[k] or [])
    out['numbers'] = dict(out['numbers'] or {})
    out['lane'] = out['lane'] or ''
    out['crows'] = sorted(set(c.upper() for c in out['crows']), key=lambda c: (len(c), c))
    out['switches'] = sorted(set(out['switches']))
    out['hashes'] = list(dict.fromkeys(out['hashes']))
    for k, v in f.items():               # keep unknown keys (check() reports them)
        if k not in out:
            out[k] = v
    return out


def save(facts, path=DB):
    tmp = path + '.tmp'
    with open(tmp, 'w', encoding='utf-8', newline='\n') as f:
        for x in facts:
            f.write(json.dumps(x, ensure_ascii=False, separators=(',', ':')) + '\n')
    os.replace(tmp, path)


def upsert(new, path=DB):
    facts = load(path)
    idx = {x['id']: i for i, x in enumerate(facts)}
    for f in new:
        f = normalize(f)
        if f['id'] in idx:
            facts[idx[f['id']]] = f
        else:
            idx[f['id']] = len(facts)
            facts.append(f)
    save(facts, path)
    return len(facts)


def lane_key(s):
    s = str(s or '').strip()
    return '#' + s if re.fullmatch(r'\d+', s) else s


def blob(f):
    return ' '.join([f['id'], f['title'], f['text'], f['lane'], ' '.join(f['crows']), ' '.join(f['switches']),
                     ' '.join(f['hashes']), ' '.join(f['refs']), ' '.join(d.get('path', '') for d in f['deleted']),
                     json.dumps(f['numbers'])]).lower()


def score(f, toks):
    if not toks:
        return 1.0
    title, text, b = f['title'].lower(), f['text'].lower(), blob(f)
    exact = {x.lower() for x in f['crows'] + f['switches'] + f['hashes'] + [f['lane'], f['id']]}
    s = 0.0
    for t in toks:
        hit = 0.0
        if t in exact:
            hit += 8
        if t in title:
            hit += 5
        hit += min(text.count(t), 3)
        if not hit and t in b:
            hit += 0.5
        if not hit:
            return 0.0               # every term must match somewhere (AND search)
        s += hit
    return s


def filt(f, a):
    if a.crow and a.crow.upper() not in f['crows'] and not re.search(r'\b%s\b' % re.escape(a.crow.upper()), f['text'].upper()):
        return False
    if a.lane and f['lane'].lower() != lane_key(a.lane).lower():
        return False
    if a.kind and f['kind'] != a.kind:
        return False
    if a.switch and not any(a.switch.lower() in s.lower() for s in f['switches']):
        return False
    return True


def line(f, long=False, width=160):
    head = '%-34s %s %-10s %-8s %s' % (f['id'][:34], f['date'], f['kind'], f['lane'][:8], f['title'])
    if not long:
        return head[:width]
    t = f['text'].replace('\n', ' ')
    return head + '\n      ' + (t[:400] + ('...' if len(t) > 400 else ''))


def cmd_search(a):
    toks = [t.lower() for t in a.terms]
    facts = [f for f in map(normalize, load()) if filt(f, a)]
    ranked = sorted(((score(f, toks), f) for f in facts), key=lambda x: x[1]['date'], reverse=True)   # newest first on ties
    ranked = sorted([(s, f) for s, f in ranked if s > 0], key=lambda x: -x[0])
    for s, f in ranked[:a.n]:
        print(line(f, a.long))
    print('-- %d match(es)%s' % (len(ranked), '' if len(ranked) <= a.n else ', showing %d (-n)' % a.n))


def cmd_lane(a):
    facts = sorted((f for f in map(normalize, load()) if f['lane'].lower() == lane_key(a.lane).lower()),
                   key=lambda f: (f['date'], f['id']))
    for f in facts:
        print(line(f, True))
    print('-- %d fact(s) for %s' % (len(facts), lane_key(a.lane)))


def cmd_show(a):
    facts = {f['id']: f for f in map(normalize, load())}
    for q in a.ids:
        hits = [facts[q]] if q in facts else [f for i, f in facts.items() if i.startswith(q)]
        if not hits:
            print('no fact %r' % q)
        for f in hits[:20]:
            print(json.dumps(f, ensure_ascii=False, indent=1))


def cmd_stats(a):
    facts = list(map(normalize, load()))
    print('facts: %d  file: %s (%.1f KB)' % (len(facts), DB, os.path.getsize(DB) / 1024 if os.path.exists(DB) else 0))
    print('by kind: ' + ', '.join('%s %d' % kv for kv in collections.Counter(f['kind'] for f in facts).most_common()))
    lanes = {f['lane'] for f in facts if f['lane'].startswith('#')}
    print('numbered lanes covered: %d' % len(lanes))
    crows = collections.Counter(c for f in facts for c in f['crows'])
    print('distinct C-rows: %d (top: %s)' % (len(crows), ', '.join('%s %d' % kv for kv in crows.most_common(6))))
    dl = [d for f in facts for d in f['deleted']]
    done = [d for d in dl if d.get('when')]
    print('deleted entries: %d (%.2f GB), of which removed: %d (%.2f GB), proposed only: %d' % (
        len(dl), sum(d.get('size_mb') or 0 for d in dl) / 1024, len(done), sum(d.get('size_mb') or 0 for d in done) / 1024,
        len(dl) - len(done)))
    print('switches named: %d, hashes: %d' % (len({s for f in facts for s in f['switches']}),
                                              len({h for f in facts for h in f['hashes']})))
    ds = sorted(f['date'] for f in facts if f['date'])
    if ds:
        print('dates: %s .. %s' % (ds[0], ds[-1]))


def cmd_check(a):
    raw = load()
    errs, warns = [], []
    seen, titles, texts = {}, collections.defaultdict(list), collections.defaultdict(list)
    for n, f in enumerate(raw, 1):
        fid = f.get('id')
        where = 'line %d (%s)' % (n, fid)
        for k in FIELDS:
            if k not in f:
                errs.append('%s: missing %s' % (where, k))
        extra = set(f) - set(FIELDS)
        if extra:
            warns.append('%s: unknown keys %s' % (where, sorted(extra)))
        if not isinstance(fid, str) or not re.fullmatch(r'[A-Za-z0-9._:\-]+', fid or ''):
            errs.append('%s: bad id' % where)
        if fid in seen:
            errs.append('%s: duplicate id (also line %d)' % (where, seen[fid]))
        seen[fid] = n
        if not re.fullmatch(r'\d{4}-\d\d-\d\d', str(f.get('date', ''))):
            errs.append('%s: bad date %r' % (where, f.get('date')))
        if f.get('kind') not in KINDS:
            errs.append('%s: bad kind %r' % (where, f.get('kind')))
        if not isinstance(f.get('title'), str) or not f.get('title', '').strip():
            errs.append('%s: empty title' % where)
        elif len(f['title']) > 200:
            warns.append('%s: title > 200 chars' % where)
        if not isinstance(f.get('text'), str):
            errs.append('%s: text not a string' % where)
        if not isinstance(f.get('numbers', {}), dict):
            errs.append('%s: numbers not an object' % where)
        for k in LIST_FIELDS:
            if not isinstance(f.get(k, []), list):
                errs.append('%s: %s not a list' % (where, k))
        for c in f.get('crows', []) or []:
            if not re.fullmatch(r'C\d+[A-Za-z0-9]*', str(c)):
                warns.append('%s: odd C-row %r' % (where, c))
        for d in f.get('deleted', []) or []:
            if not isinstance(d, dict) or 'path' not in d or 'size_mb' not in d:
                errs.append('%s: deleted entry needs path + size_mb' % where)
        titles[(f.get('lane'), f.get('title'))].append(fid)
        if len(f.get('text') or '') > 40:
            texts[f.get('text')].append(fid)
    for (lane, t), ids in titles.items():
        if len(ids) > 1:
            warns.append('duplicate title %r (lane %s): %s' % (t[:60], lane, ids[:5]))
    for t, ids in texts.items():
        if len(ids) > 1:
            errs.append('identical text in %s' % ids[:5])
    big = os.path.getsize(DB) if os.path.exists(DB) else 0
    for e in errs[:50]:
        print('ERROR', e)
    for w in warns[:30]:
        print('warn ', w)
    print('check: %d facts, %d error(s), %d warning(s), %.1f KB' % (len(raw), len(errs), len(warns), big / 1024))
    return 1 if errs else 0


def cmd_add(a):
    date = a.date or datetime.date.today().isoformat()
    facts = load()
    fid = a.id
    if not fid:
        n = sum(1 for f in facts if f['id'].startswith('%s-%s-' % (a.kind, date))) + 1
        fid = '%s-%s-%03d' % (a.kind, date, n)
    nums = {}
    for kv in a.num or []:
        k, _, v = kv.partition('=')
        try:
            nums[k] = float(v) if '.' in v else int(v)
        except ValueError:
            nums[k] = v
    dels = []
    for kv in a.deleted or []:
        p, _, mb = kv.rpartition('=')
        dels.append({'path': p, 'size_mb': float(mb), 'when': date})
    f = {'id': fid, 'date': date, 'kind': a.kind, 'lane': lane_key(a.lane), 'crows': a.crow or [], 'title': a.title,
         'text': a.text, 'numbers': nums, 'hashes': a.hash or [], 'switches': a.switch or [], 'deleted': dels, 'refs': a.ref or []}
    upsert([f])
    print('added', fid)


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    sp = p.add_subparsers(dest='cmd', required=True)
    s = sp.add_parser('search'); s.add_argument('terms', nargs='*')
    for x in (s,):
        x.add_argument('--crow'); x.add_argument('--lane'); x.add_argument('--kind', choices=KINDS); x.add_argument('--switch')
        x.add_argument('-n', type=int, default=15); x.add_argument('--long', action='store_true')
    s.set_defaults(fn=cmd_search)
    s = sp.add_parser('lane'); s.add_argument('lane'); s.set_defaults(fn=cmd_lane)
    s = sp.add_parser('show'); s.add_argument('ids', nargs='+'); s.set_defaults(fn=cmd_show)
    sp.add_parser('stats').set_defaults(fn=cmd_stats)
    sp.add_parser('check').set_defaults(fn=cmd_check)
    s = sp.add_parser('add')
    s.add_argument('--kind', required=True, choices=KINDS); s.add_argument('--title', required=True); s.add_argument('--text', required=True)
    s.add_argument('--lane', default=''); s.add_argument('--date'); s.add_argument('--id')
    for k in ('crow', 'switch', 'hash', 'ref', 'num', 'deleted'):
        s.add_argument('--' + k, action='append')
    s.set_defaults(fn=cmd_add)
    a = p.parse_args(argv)
    return a.fn(a) or 0


if __name__ == '__main__':
    sys.exit(main())
