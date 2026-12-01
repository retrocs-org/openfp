# SPDX-License-Identifier: MIT
import importlib.util,json,sys,tempfile,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'tools'))
from ai_web_report import export
class Reports(unittest.TestCase):
 def test_paired_report_and_replay(self):
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);source=p/'source';source.mkdir();(source/'replays').mkdir();(source/'replays'/'one.ofprep').write_bytes((ROOT/'tests/replays/classic-23.ofprep').read_bytes())
   teams=[dict(stall_episodes=1,rescued=3,flag_captures=1,objective_score=10),dict(stall_episodes=4,rescued=1,flag_captures=0,objective_score=2)]
   games=[dict(candidate_team=i,result=dict(winner=i,time_up=False,teams=teams),replay='replays/one.ofprep') for i in (0,1)]
   row=dict(id='pair-1',status='ok',map='/private/map.ofpmap',goal='flag',level='hard',seed=1,games=games,command=['SENSITIVE_LOCAL_PATH'])
   (source/'results.jsonl').write_text(json.dumps(row)+'\n'+json.dumps(dict(row,id='pair-2',status='timeout'))+'\n')
   r=export(source,p/'report','Fixture');self.assertEqual(r['completed'],1);self.assertEqual(r['excluded'],1);self.assertEqual(r['groups'][0]['wins'],2);self.assertIsNone(r['groups'][0]['interval'])
   out=(p/'report'/'report.json').read_text();self.assertNotIn('SENSITIVE',out);self.assertNotIn('/private/',out);self.assertNotIn('command',out)
   self.assertTrue((p/'report'/'sample-0.ofprep').exists())
   with self.assertRaises(ValueError):export(source,p/'report','Replace')
   row['games'][0]['replay']='../escape.ofprep';(source/'results.jsonl').write_text(json.dumps(row)+'\n')
   with self.assertRaises(ValueError):export(source,p/'escape','Bad')
 def test_self_play(self):
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);r=dict(id='one',status='ok',map='map.ofpmap',goal='hill',level='normal',result=dict(winner=1,time_up=True,teams=[{},{}]))
   (p/'results.jsonl').write_text(json.dumps(r)+'\n');out=export(p,p/'out','Self play');self.assertEqual(out['kind'],'self-play');self.assertEqual(out['groups'][0]['losses'],1);self.assertNotIn('summary',out)
if __name__=='__main__':unittest.main()
