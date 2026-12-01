#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('fairness', ROOT/'tools/map_fairness.py')
fairness = importlib.util.module_from_spec(spec); spec.loader.exec_module(fairness)

class FairnessTests(unittest.TestCase):
    def test_report_and_replay_identity(self):
        engine = Path(os.environ['OFP_MATCH']).resolve()
        map_path = ROOT/'data/maps/dm-dome-six.ofpmap'
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory); (root/'maps').mkdir(); (root/'replays').mkdir()
            snapshot=root/'maps/dome.ofpmap';snapshot.write_bytes(map_path.read_bytes())
            replay=root/'replays/sample.ofprep'
            subprocess.run([str(engine),'evaluate','--map',str(snapshot),'--goal','annihilation','--minutes','1','--side','2','--seed','42','--out',str(replay)],check=True,capture_output=True)
            name='dome <script>fixture</script>'
            (root/'manifest.json').write_text(json.dumps({'maps':[{'name':name,'source':'original.ofpmap','snapshot':'maps/dome.ofpmap','sha256':hashlib.sha256(snapshot.read_bytes()).hexdigest()}]}))
            (root/'results.jsonl').write_text(json.dumps({'status':'ok','map':name,'replay':'replays/sample.ofprep'})+'\n')
            reports=fairness.collect(engine,[],root)
            self.assertEqual(reports[0]['samples'],1)
            self.assertTrue(reports[0]['arena'])
            self.assertEqual(len(reports[0]['routes']),reports[0]['height'])
            self.assertTrue(any(set(row)-{'0'} for row in reports[0]['routes']))
            output=root/'report.html'
            subprocess.run([os.environ.get('PYTHON','python3'),str(ROOT/'tools/map_fairness.py'),'--engine',str(engine),'--results',str(root),'--out',str(output)],check=True,capture_output=True)
            self.assertIn('\\u003cscript\\u003e',output.read_text()); self.assertNotIn('<script>fixture',output.read_text())
            alternate=root/'alternate.ofpmap';alternate.write_text(snapshot.read_text().replace('name=','name=Changed '))
            result=subprocess.run([str(engine),'fairness',str(alternate),'--replay',str(replay)],capture_output=True,text=True)
            self.assertNotEqual(result.returncode,0);self.assertIn('differs',result.stderr)
            (root/'manifest.json').write_text((root/'manifest.json').read_text().replace('maps/dome.ofpmap','../outside.ofpmap'))
            with self.assertRaises(ValueError):fairness.collect(engine,[],root)

if __name__=='__main__':unittest.main()
