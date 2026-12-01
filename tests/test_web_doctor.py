# SPDX-License-Identifier: MIT
import json,os,socketserver,subprocess,tempfile,threading,unittest,shutil
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
class Doctor(unittest.TestCase):
 def test_configuration_assets_validator_and_mail_probe(self):
  with tempfile.TemporaryDirectory() as tmp:
   base=Path(tmp);site=base/'site';shutil.copytree(ROOT/'public-website/inc',site/'inc');(site/'data').mkdir()
   manifest=json.loads((ROOT/'public-website/assets/runtime.json').read_text());(site/'assets').mkdir()
   for name in manifest['artifacts']:
    target=site/name[len('public-website/'):];target.parent.mkdir(parents=True,exist_ok=True);target.symlink_to(ROOT/name)
   (site/'assets/runtime.json').write_text(json.dumps(manifest))
   config=dict(db=dict(dsn=os.environ.get('OFP_ACCOUNT_TEST_DSN','mysql:unix_socket=/tmp/ofp-doctor-unavailable.sock;dbname=openfp_account_test'),user=os.environ.get('OFP_ACCOUNT_TEST_USER','root'),password='',create_tables=True),accounts=dict(require_email_verification=False),smtp=dict(host='',password='NEVER_PRINT_THIS'),site=dict(ofp_match=os.environ.get('OFP_TEST_MATCH','')))
   def run(smtp=False):
    text=json.dumps(config);(site/'config.inc.php').write_text('<?php return json_decode('+json.dumps(text)+',true);')
    process=subprocess.run(['php',str(site/'inc/doctor.php'),'--config',str(site/'config.inc.php'),'--json']+(['--smtp'] if smtp else []),capture_output=True,text=True,timeout=30)
    self.assertNotIn('NEVER_PRINT_THIS',process.stdout+process.stderr);self.assertEqual(process.stderr,'');report=json.loads(process.stdout);return process,{r['check']:r for r in report['checks']}
   process,report=run();self.assertEqual(report['browser assets']['status'],'PASS');self.assertEqual(report['map validator']['status'],'PASS');self.assertEqual(report['site data']['status'],'PASS');self.assertEqual(list((site/'data').iterdir()),[])
   self.assertEqual(report['database schema']['status'],'PASS' if os.environ.get('OFP_ACCOUNT_TEST_DSN') else 'FAIL')
   manifest['core_id']='0'*64;(site/'assets/runtime.json').write_text(json.dumps(manifest));_,report=run();self.assertEqual(report['map validator']['status'],'FAIL');manifest['core_id']=json.loads((ROOT/'public-website/assets/runtime.json').read_text())['core_id'];(site/'assets/runtime.json').write_text(json.dumps(manifest))
   commands=[]
   class SMTP(socketserver.StreamRequestHandler):
    def handle(self):
     self.wfile.write(b'220 fixture\r\n')
     while line:=self.rfile.readline():
      commands.append(line.decode().split()[0]);self.wfile.write(b'250 fixture\r\n')
      if line.startswith(b'QUIT'):break
   with socketserver.TCPServer(('127.0.0.1',0),SMTP) as server:
    thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
    try:
     config['smtp'].update(host='127.0.0.1',port=server.server_address[1],encryption='none',ehlo='localhost',**{'from':'fixture@example.invalid'})
     _,report=run(True);self.assertEqual(report['SMTP connection']['status'],'PASS');self.assertEqual(commands,['EHLO','QUIT'])
     config['smtp']['port']=70000;_,report=run();self.assertEqual(report['SMTP configuration']['status'],'FAIL')
    finally:server.shutdown();thread.join()
if __name__=='__main__':unittest.main()
