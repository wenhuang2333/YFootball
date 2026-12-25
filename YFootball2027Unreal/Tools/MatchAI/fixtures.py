"""Extract the game's nine boards and local cards into a deterministic, read-only test fixture."""
import json, re, sys
from pathlib import Path

ue = Path(__file__).resolve().parents[2]
data = json.loads((ue/'Content/Data/club_rosters.json').read_text())['rosters']
tactics = (ue/'Source/YFootball2027Unreal/Data/FootballTactics.cpp').read_text()
part = tactics.split('GetFormationPresetSlots(EFormationPreset Preset)')[1].split('GetAllPositions()')[0]
boards = {}
for label, section in re.findall(r'case EFormationPreset::F_(\d+):(.*?)};', part, re.S):
    boards[label] = re.findall(r'MkSlot\(\s*([\d.\-]+)f,\s*([\d.\-]+)f, TEXT\("(\w+)"\)', section)
assert len(boards) == 9 and all(len(b) == 11 for b in boards.values())
styles = dict(GK=7, CB=5, LB=4, RB=4, DMF=2, CMF=0, AMF=1, LMF=4, RMF=4, LWF=4, RWF=4, SS=3, CF=1)
stats = """speed burst stamina strength agility balance jumping foot_power first_touch ball_control dribbling short_pass long_pass
           through_pass crossing finishing shot_power long_shot heading tackling sliding interception marking def_awareness def_engagement
           vision positioning gk_awareness gk_catching gk_reflexes gk_reach gk_saving""".split()
skills = '两次触球 施丹式转身 挑球过顶 远射 远距离弧线球 外部弧线球 精确横传球 精准长传 点球专家 守门员扑点球 头球 一脚传球'.split()
traits = '惊人突破 长球专家 重炮手 疾速子弹 魔术师 内切突破 提前传中手'.split()

def flags(card, field, order):
    tags = set(re.split('[;；,，]', ';'.join(card[field])))
    return [int(x in tags) for x in order]

def order_card(c, pos):
    adj = {'LMF':['LWF','LB'], 'RMF':['RWF','RB'], 'CMF':['DMF','AMF'], 'DMF':['CMF'], 'CF':['SS']}
    return (pos == c['pos'], c['pos'] in adj.get(pos, []), (pos=='GK') == (c['pos']=='GK'), c['ovr'], -c['id'])

with Path(sys.argv[1]).open('w') as out:
    for label, board in boards.items():
        for team in ['100','101','173','109','108','102']:
            pool = data[team].copy()
            for x, y, pos in board:
                c = max(pool, key=lambda p: order_card(p,pos))
                pool.remove(c)
                print(label, team, x, y, pos, styles[pos], c['id'], c['ovr'], c['height_cm']/100,
                      c['weight_kg'], int(c['foot']=='L'), *[c['stats'][k] for k in stats],
                      *flags(c, 'skills', skills), *flags(c, 'ai_traits', traits),
                      c['name_cn'].replace(' ', '_'), file=out)
