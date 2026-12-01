# SPDX-License-Identifier: MIT
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time
import unittest
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import ai_duel
ENGINE=os.environ.get('OFP_MATCH',str(ROOT/'build/ofp_match'))
class DuelTests(unittest.TestCase):
    def test_pair_uncertainty(self):
        def pair(seed,score):
            return dict(status='ok',goal='flag',map_sha256='same-map',seed=seed,games=[
                dict(candidate_team=side,result=dict(winner=-1 if score==.5 else side if score==1 else 1-side,time_up=False))
                for side in (0,1)])
        self.assertIsNone(ai_duel.summarize([pair(1,0),pair(1,1)])['all']['paired_bootstrap_95'])
        summary=ai_duel.summarize([pair(1,0),pair(2,1)])['all']
        self.assertEqual(summary['uncertainty_clusters'],2)
        self.assertEqual(summary['paired_bootstrap_95'],[0,1])
        self.assertEqual(ai_duel.summarize([pair(1,.5),pair(2,.5)])['all']['paired_bootstrap_95'],[.5,.5])
    def test_incomplete_pair_excluded(self):
        record=dict(status='error',goal='flag',games=[dict(candidate_team=0,result=dict(winner=0,time_up=False))])
        self.assertEqual(ai_duel.summarize([record])['all']['games'],0)
    def test_direct_swapped_engines_and_replay(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder=Path(tmp)/'results'
            run=subprocess.run([sys.executable,str(ROOT/'tools/ai_tournament.py'),'--engine',ENGINE,'--opponent-engine',ENGINE,
                '--map',str(ROOT/'data/maps/ctf-duel-at-dawn.ofpmap'),'--profiles','server','--levels','normal',
                '--minutes','1','--matches','2','--jobs','2','--out',str(folder)],capture_output=True,text=True,timeout=30)
            self.assertEqual(run.returncode,0,run.stdout+run.stderr)
            rows=[json.loads(v) for v in (folder/'results.jsonl').read_text().splitlines()]
            self.assertEqual(len(rows),2);self.assertTrue(all(v['status']=='ok' for v in rows))
            for row in rows:self.assertEqual([g['candidate_team'] for g in row['games']],[0,1])
            summary=json.loads((folder/'comparison.json').read_text())['all']
            self.assertEqual(summary['candidate_score'],.5);self.assertEqual(summary['paired_bootstrap_95'],[.5,.5])
            manifest=json.loads((folder/'manifest.json').read_text())
            self.assertEqual(manifest['engines']['candidate']['sha256'],manifest['engines']['baseline']['sha256'])
            for path in (folder/'replays').glob('*.ofprep'):
                result=subprocess.run([ENGINE,'verify',str(path)],capture_output=True,text=True)
                self.assertEqual(result.returncode,0,result.stdout+result.stderr)
    def test_incompatible_and_timeout_kill_peers(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);fake=root/'bad-engine'
            fake.write_text('#!/usr/bin/env python3\nprint("{\\"kind\\":\\"input\\",\\"tick\\":999}",flush=True)\nimport time\ntime.sleep(30)\n');fake.chmod(0o755)
            opts=['--map',str(ROOT/'data/maps/ctf-duel-at-dawn.ofpmap'),'--minutes','1']
            with self.assertRaisesRegex(ValueError,'incompatible'):
                ai_duel.compete(Path(ENGINE),fake,opts,0,None,threading.Event(),time.monotonic()+2,root/'error.log')
            fake.write_text('#!/usr/bin/env python3\nimport time\ntime.sleep(30)\n')
            with self.assertRaises(TimeoutError):
                ai_duel.compete(fake,fake,opts,0,None,threading.Event(),time.monotonic()+.1,root/'timeout.log')
if __name__=='__main__':unittest.main()
