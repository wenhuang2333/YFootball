"""Index existing artwork without copying files. Run from any working directory."""
from pathlib import Path
from collections import defaultdict, Counter
import hashlib
import json
import unicodedata

project = Path(__file__).resolve().parents[1]
root = project.parent / 'card'
data = project / 'Content/Data'
leagues = {
    '英格兰足球超级联赛': 'Premier_League', '西班牙足球甲级联赛': 'La_Liga',
    '德国足球甲级联赛': 'Bundesliga', '法国足球甲级联赛': 'Ligue_1',
    '意大利足球甲级联赛': 'Serie_A', '中国足球超级联赛': 'Chinese_Super_League',
}

def norm(name):
    return unicodedata.normalize('NFC', name).casefold().strip()

def images(folder):
    for path in sorted(folder.rglob('*')):
        if path.suffix.lower() not in {'.png','.jpg','.jpeg'} or path.name.startswith('.'):
            continue
        if not path.is_file() or not path.resolve().is_relative_to(root):
            continue
        yield path

def build():
    rows = {}
    by_name = defaultdict(list)
    sources = {norm(k):v for k,v in json.loads((root/'普通卡/code/card_manifest.json').read_text()).items()}
    by_club = defaultdict(list)
    for folder in [*leagues.values(), 'General']:
        for path in images(root/'普通卡'/folder):
            rel = path.relative_to(root/'普通卡').as_posix()
            key = hashlib.sha256(('local:'+rel).encode()).hexdigest()
            rows[key] = ['普通',path.relative_to(root).as_posix(), '']
            source = sources.get(norm(rel),{})
            name = norm(source.get('en_name',path.stem))
            by_name[folder,name].append(key)
            by_club[folder,name,source.get('club')].append(key)
    rosters = json.loads((data/'club_rosters.json').read_text())['rosters']
    candidates = defaultdict(set)
    for roster in rosters.values():
        for p in roster:
            if p.get('is_placeholder'):
                continue
            folder = leagues.get(p['league_cn'],'General')
            name = norm(p['name_en'])
            matches = by_club[folder,name,p['club_cn']] or by_name[folder,name]
            if len(matches)>1:
                exact = [k for k in matches if norm(Path(rows[k][1]).stem)==name]
                if exact:
                    matches = exact
            if len(matches)==1:
                candidates[matches[0]].add(str(p['id']))
    for key, ids in candidates.items():
        if len(ids)==1:
            rows[key][2] = ids.pop()
    for group in ['现役球员','历史球员']:
        for path in images(root/group):
            rel = path.relative_to(root)
            series = rel.parts[1].split('卡')[0].strip()
            if '模板' in path.stem or '样板' in path.stem:
                if '空模板' in path.stem:
                    rows['blank-'+series] = [series,rel.as_posix(),'']
                continue
            # Keep the same identity as previously published special cards.
            key = hashlib.sha256(path.read_bytes()).hexdigest()
            if key in rows and rows[key][0] != series:
                raise ValueError(f'conflicting series for {rel}')
            rows.setdefault(key, [series,rel.as_posix(),''])
    if not candidates or not any(k.startswith('blank-') for k in rows):
        raise ValueError('missing card library')
    output = []
    for key, fields in sorted(rows.items()):
        assert not any(c in ''.join(fields) for c in '\t\r\n')
        output.append('\t'.join([key,*fields])+'\n')
    (data/'card_art.tsv').write_text(''.join(output), encoding='utf-8')
    print(Counter(r[0] for r in rows.values()), 'roster IDs',sum(bool(r[2]) for r in rows.values()))

if __name__=='__main__':
    build()
