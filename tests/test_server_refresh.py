# SPDX-License-Identifier: MIT
"""Refresh safety with temporary binaries/units and a mocked systemctl only."""
import json,os,signal,subprocess,tempfile,time,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
class Refresh(unittest.TestCase):
    def run_refresh(self,mode):
        with tempfile.TemporaryDirectory(prefix='openfp-refresh-') as directory:
            root=Path(directory);commands=root/'bin';commands.mkdir();source=root/'source';source.mkdir();build=source/'build-server';build.mkdir();unit=root/'ofp-server.service';unit.write_text('old unit\n');binary=root/'ofp_server';config=root/'server.cfg';config.write_text('public=no\n');state=root/'state';state.mkdir()
            newunit=source/'packaging/systemd/ofp-server.service';newunit.parent.mkdir(parents=True);newunit.write_text((ROOT/'packaging/systemd/ofp-server.service').read_text())
            old='#!/bin/bash\nif [[ $1 == --features ]]; then '+('exit 1' if mode=='unsupported' else 'echo maintenance=1')+'; else echo old; fi\n'
            binary.write_text(old);binary.chmod(0o755)
            candidate=build/'ofp_server';candidate.write_text('#!/bin/bash\nif [[ $1 == --features ]]; then echo maintenance=1; else echo new; fi\n');candidate.chmod(0o755)
            def command(name,body):
                p=commands/name;p.write_text('#!/bin/bash\n'+body+'\n');p.chmod(0o755)
            command('id','echo 0');command('pkg-config','exit 0');command('flock','exit 0');command('nproc','echo 2');command('cmake','exit 0')
            command('git','if [[ "$*" == *branch* ]]; then echo main; fi\nexit 0')
            control=root/'control.json';control.write_text(json.dumps({'active':True,'starts':0,'mode':mode,'events':[]}))
            manager=commands/'systemctl';manager.write_text('''#!/usr/bin/env python3
import json,os,sys
from pathlib import Path
p=Path(os.environ['REFRESH_CONTROL']);s=json.loads(p.read_text());a=sys.argv[1:];s['events'].append(a);status=0
if a[0]=='show':print(os.environ['REFRESH_UNIT'])
elif a[0]=='is-active':status=0 if s['active'] else 3
elif a[0]=='kill':
 if '--signal=USR1' in a and s['mode']!='cancel':s['active']=False
 if '--signal=USR2' in a:s['active']=True
elif a[0]=='stop':s['active']=False
elif a[0]=='start':
 s['starts']+=1
 if s['mode']=='rollback' and s['starts']==1:status=1
 else:s['active']=True
temporary=p.with_suffix('.tmp');temporary.write_text(json.dumps(s));temporary.replace(p);sys.exit(status)
''');manager.chmod(0o755)
            script=(ROOT/'scripts/refresh-openfp-server.sh').read_text()
            replacements={'SOURCE=/root/openfp':'SOURCE='+str(source),'BINARY=/usr/bin/ofp_server':'BINARY='+str(binary),'CONFIG=/etc/ofp-server/server.cfg':'CONFIG='+str(config),'STATE=/var/lib/ofp-server':'STATE='+str(state),'/run/lock/ofp-server-refresh.lock':str(root/'lock'),'/var/backups/ofp-server':str(root/'backups'),'/etc/systemd/system/ofp-server.service':str(unit)}
            for oldtext,newtext in replacements.items():script=script.replace(oldtext,newtext)
            runner=root/'refresh.sh';runner.write_text(script)
            env={**os.environ,'PATH':str(commands)+':'+os.environ['PATH'],'REFRESH_CONTROL':str(control),'REFRESH_UNIT':str(unit)}
            process=subprocess.Popen(['bash',str(runner)],env=env,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
            if mode=='cancel':
                deadline=time.monotonic()+8
                while time.monotonic()<deadline:
                    if any('--signal=USR1' in a for a in json.loads(control.read_text())['events']):break
                    time.sleep(.05)
                else:self.fail('maintenance never requested')
                process.send_signal(signal.SIGTERM)
            output,errors=process.communicate(timeout=12);result=json.loads(control.read_text());self.assertTrue(result['active'],(output,errors,result))
            signals=[a for a in result['events'] if a[0]=='kill'];stops=[a for a in result['events'] if a[0]=='stop']
            if mode=='success':
                self.assertEqual(process.returncode,0,(output,errors));self.assertIn('TimeoutStopSec=35min',unit.read_text());self.assertIn('echo new',binary.read_text());self.assertEqual(len(signals),1)
            else:
                self.assertNotEqual(process.returncode,0,(output,errors));self.assertEqual(binary.read_text(),old);self.assertEqual(unit.read_text(),'old unit\n')
                if mode=='unsupported':self.assertFalse(signals);self.assertFalse(stops)
                if mode=='cancel':self.assertTrue(any('--signal=USR2' in a for a in signals));self.assertFalse(stops)
                if mode=='rollback':self.assertEqual(result['starts'],2)
    def test_success(self):self.run_refresh('success')
    def test_unsupported_stays_running(self):self.run_refresh('unsupported')
    def test_cancel_resumes_original(self):self.run_refresh('cancel')
    def test_failed_start_restores_binary_and_unit(self):self.run_refresh('rollback')
if __name__=='__main__':unittest.main()
