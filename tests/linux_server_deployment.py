#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Full systemd/HTTPS/UDP smoke test. Run ONLY in a disposable Linux VM as root.

Requires OFP_DISPOSABLE_LINUX_TEST=1, CMake, compiler, libcurl/SQLite headers,
PHP 8.1+ with PDO MySQL, a running MariaDB, OpenSSL and systemd. No production
accounts or endpoints are used: this VM temporarily resolves the account domain
to its loopback TLS fixture, trusted by a temporary CA installed only in the VM.
"""
import base64
import http.client
import http.server
import json
import os
from pathlib import Path
import queue
import re
import shutil
import socket
import ssl
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse

DOMAIN='openfp.retrocs.org'
SOURCE=Path(__file__).resolve().parents[1]

def run(args, **kw):
    return subprocess.run([str(x) for x in args],check=True,**kw)

def main():
    if sys.platform!='linux' or os.geteuid()!=0 or os.environ.get('OFP_DISPOSABLE_LINUX_TEST')!='1':
        raise SystemExit('Run only as root in a disposable Linux VM with OFP_DISPOSABLE_LINUX_TEST=1.')
    for path in ['/etc/ofp-server','/var/lib/ofp-server','/usr/bin/ofp_server','/usr/local/share/ca-certificates/ofp-deployment-fixture.crt']:
        if Path(path).exists(): raise SystemExit('Refusing to modify an existing server/test installation: '+path)
    if subprocess.run(['mariadb','--batch','--skip-column-names','-e',"SHOW DATABASES LIKE 'openfp_account_test'"],capture_output=True,text=True,check=True).stdout.strip():
        raise SystemExit('Refusing to reuse an existing openfp_account_test database.')
    hosts=Path('/etc/hosts');before_hosts=hosts.read_bytes()
    ca=Path('/usr/local/share/ca-certificates/ofp-deployment-fixture.crt')
    fixture=Path(tempfile.mkdtemp(prefix='ofp-linux-deployment-'))
    processes=[];clients=[];tls=None;created_db=False
    log=(fixture/'deployment.log').open('w')
    def wait_for(check,seconds=20):
        end=time.monotonic()+seconds
        while time.monotonic()<end:
            try:
                value=check()
                if value:return value
            except (OSError,AssertionError):pass
            time.sleep(.2)
        raise AssertionError('Deployment condition timed out; see '+str(fixture))
    try:
        site=fixture/'website';shutil.copytree(SOURCE/'public-website',site,ignore=shutil.ignore_patterns('config.inc.php','data'))
        run(['mariadb','-e','CREATE DATABASE openfp_account_test CHARACTER SET utf8mb4']);created_db=True
        config={'db':{'dsn':'mysql:unix_socket=/run/mysqld/mysqld.sock;dbname=openfp_account_test;charset=utf8mb4','user':'root','password':'','create_tables':False},'accounts':{'require_email_verification':False},'listing':{'probe':True,'rate_limit':1000},'smtp':{}}
        encoded=base64.b64encode(json.dumps(config).encode()).decode()
        (site/'config.inc.php').write_text("<?php return json_decode(base64_decode('"+encoded+"'),true);")
        run(['php',site/'inc/migrate.php','up'],stdout=log,stderr=log)
        (site/'router.php').write_text("<?php $_SERVER['HTTPS']='on'; return false;")
        with socket.socket() as sock:sock.bind(('127.0.0.1',0));php_port=sock.getsockname()[1]
        php=subprocess.Popen(['php','-S',f'127.0.0.1:{php_port}',str(site/'router.php')],cwd=site,stdout=log,stderr=log);processes.append(php)
        wait_for(lambda:socket.create_connection(('127.0.0.1',php_port),timeout=.1).close() is None)
        run(['openssl','req','-x509','-newkey','rsa:2048','-nodes','-days','1','-subj','/CN='+DOMAIN,'-addext','subjectAltName=DNS:'+DOMAIN,'-keyout',fixture/'tls.key','-out',fixture/'tls.crt'],stdout=log,stderr=log)
        shutil.copy2(fixture/'tls.crt',ca);run(['update-ca-certificates'],stdout=log,stderr=log)
        hosts.write_bytes(before_hosts+b'\n127.0.0.1 '+DOMAIN.encode()+b' # OpenFP disposable deployment test\n')
        assert socket.gethostbyname(DOMAIN)=='127.0.0.1'
        class Proxy(http.server.BaseHTTPRequestHandler):
            def do_GET(self):self.forward()
            def do_POST(self):self.forward()
            def log_message(self,*args):pass
            def forward(self):
                conn=http.client.HTTPConnection('127.0.0.1',php_port,timeout=10)
                body=self.rfile.read(int(self.headers.get('Content-Length',0)))
                headers={k:v for k,v in self.headers.items() if k.lower() not in ['connection','accept-encoding']}
                conn.request(self.command,self.path,body,headers);res=conn.getresponse();data=res.read()
                self.send_response(res.status)
                for k,v in res.getheaders():
                    if k.lower() not in ['connection','transfer-encoding','content-length']:self.send_header(k,v)
                self.send_header('Content-Length',str(len(data)));self.end_headers();self.wfile.write(data);conn.close()
        tls=http.server.ThreadingHTTPServer(('127.0.0.1',443),Proxy)
        ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER);ctx.load_cert_chain(fixture/'tls.crt',fixture/'tls.key')
        tls.socket=ctx.wrap_socket(tls.socket,server_side=True);threading.Thread(target=tls.serve_forever,daemon=True).start()
        def api(values=None,path='/account/api/'):
            conn=http.client.HTTPSConnection(DOMAIN,timeout=10)
            conn.request('POST' if values is not None else 'GET',path,urllib.parse.urlencode(values) if values is not None else None,{'Content-Type':'application/x-www-form-urlencoded'})
            res=conn.getresponse();data=res.read().decode();conn.close()
            assert res.status==200,(res.status,data)
            return dict(line.split('=',1) for line in data.splitlines() if '=' in line) if path.startswith('/account/api/') else json.loads(data)
        def setup_pin(username,password,name):
            def page(values=None,cookie=''):
                connection=http.client.HTTPSConnection(DOMAIN,timeout=10)
                connection.request('POST' if values else 'GET','/account/',urllib.parse.urlencode(values) if values else None,
                                   {'Cookie':cookie,'Content-Type':'application/x-www-form-urlencoded'})
                response=connection.getresponse();body=response.read().decode();headers=dict(response.getheaders());connection.close()
                assert response.status in (200,303),(response.status,body[:160])
                return headers,body
            def csrf(body):return re.search(r'name="csrf" value="([0-9a-f]+)"',body).group(1)
            headers,body=page();cookie=headers['Set-Cookie'].split(';',1)[0]
            headers,body=page({'action':'login','csrf':csrf(body),'username':username,'password':password},cookie)
            cookie=headers['Set-Cookie'].split(';',1)[0];_,body=page(cookie=cookie)
            page({'action':'server_pair_start','csrf':csrf(body),'server_name':name},cookie)
            _,body=page(cookie=cookie)
            return re.search(r'<code class="account-pairing-code">([0-9A-HJKMNP-TV-Z]{5}-[0-9A-HJKMNP-TV-Z]{5})</code>',body).group(1)
        password='disposable-fixture-password-123';join_password='fixture-join-password'
        owner=api({'action':'register','username':'FixtureOwner','email':'owner@example.invalid','password':password})
        admin=api({'action':'register','username':'FixtureAdmin','email':'admin@example.invalid','password':password})
        api({'action':'register','username':'FixturePlayer','email':'player@example.invalid','password':password})
        source=fixture/'source';shutil.copytree(SOURCE,source,ignore=shutil.ignore_patterns('.git','build','build-*','release','work','__pycache__','config.inc.php'))
        seed=fixture/'seed';seed.mkdir();cfg=seed/'server.cfg'
        cfg.write_text('name = Deployment fixture\nport = 29921\npublic = yes\nlisting_url = https://'+DOMAIN+'/api/\npassword = '+join_password+'\nmanual_start = yes\ndatabase = ofp_server.db\nowner_file = server-owner.ini\nlog_file = ofp_server.log\n')
        run(['sh',source/'tools/install_server_service.sh','--from',seed,'--no-start'],cwd=source,stdout=log,stderr=log)
        assert subprocess.run(['systemctl','is-active','--quiet','ofp-server']).returncode!=0
        pin=setup_pin('FixtureOwner',password,'Deployment fixture')
        login=run(['runuser','-u','ofp-server','--','/usr/bin/ofp_server','-c','/etc/ofp-server/server.cfg','--pair'],cwd='/var/lib/ofp-server',input=pin+'\n',text=True,capture_output=True)
        assert password not in login.stdout+login.stderr
        credential=Path('/var/lib/ofp-server/server-owner.ini');assert credential.stat().st_mode&0o777==0o600
        private=credential.read_text();assert password not in private and 'session=' not in private
        owned_id=re.search(r'^server=([0-9a-f]{32})$',private,re.M).group(1)
        run(['systemctl','start','ofp-server'])
        assert subprocess.check_output(['systemctl','show','ofp-server','--property=User','--value'],text=True).strip()=='ofp-server'
        wait_for(lambda:any(s['name']=='Deployment fixture' for s in api(path='/api/?format=json')['servers']))
        probe=source/'build-service/ofp_deployment_client'
        class Client:
            def __init__(self,name,cloud=True,join=join_password):
                self.p=subprocess.Popen([str(probe),'127.0.0.1','29921',name,'cloud' if cloud else 'local'],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=log,text=True,bufsize=1)
                self.lines=queue.Queue();clients.append(self)
                self.p.stdin.write(password+'\n'+join+'\n');self.p.stdin.flush()
                def reader():
                    for line in self.p.stdout:self.lines.put(line.strip())
                threading.Thread(target=reader,daemon=True).start()
            def expect(self,text,timeout=20,prefix=False):
                end=time.monotonic()+timeout;seen=[]
                while time.monotonic()<end:
                    try:line=self.lines.get(timeout=.2)
                    except queue.Empty:continue
                    seen.append(line)
                    if line==text or (prefix and line.startswith(text)):return
                raise AssertionError((text,seen,'see '+str(fixture)))
            def close(self):
                if self.p.poll() is None:
                    self.p.stdin.write('quit\n');self.p.stdin.flush();self.p.wait(timeout=5)
        # The same compiled clients and real daemon enforce public cloud policy and passwords.
        local=Client('FixtureLocal',False);local.expect('FAILED CLOUD');local.close()
        wrong=Client('FixturePlayer',True,'wrong');wrong.expect('FAILED PASSWORD');wrong.close()
        wrong_owner=Client('FixtureOwner',True,'wrong');wrong_owner.expect('FAILED PASSWORD');wrong_owner.close()
        owner_client=Client('FixtureOwner');owner_client.expect('JOINED');owner_client.expect('ADMIN 1')
        admin_client=Client('FixtureAdmin');admin_client.expect('JOINED');admin_client.expect('ADMIN 0')
        owner_client.p.stdin.write('@request FixtureAdmin\n');owner_client.p.stdin.flush();owner_client.expect('SOCIAL 0 0 1 0')
        admin_client.p.stdin.write('@accept FixtureOwner\n');admin_client.p.stdin.flush();admin_client.expect('SOCIAL 0 1 0 0')
        owner_client.p.stdin.write('@invite FixtureAdmin\n');owner_client.p.stdin.flush();owner_client.expect('SOCIAL 0 1 0 0')
        admin_client.p.stdin.write('@social\n');admin_client.p.stdin.flush();admin_client.expect('SOCIAL 0 1 0 1');admin_client.expect('INVITE_PASSWORD 1')
        # Exercise website functions through PHP against the real test database.
        def manage(action,target):
            code='require $argv[1]."/inc/accounts.php"; ofp_owned_server_manage(ofp_db(),$argv[2],$argv[3],$argv[4],$argv[5]);'
            run(['php','-r',code,site,owned_id,owner['id'],action,target],stdout=log,stderr=log)
        manage('add','FixtureAdmin');admin_client.expect('ADMIN 1',30)
        admin_client.p.stdin.write('/kick FixtureOwner\n');admin_client.p.stdin.flush();time.sleep(1)
        assert owner_client.p.poll() is None
        target=Client('FixturePlayer');target.expect('JOINED');target.expect('ADMIN 0')
        admin_client.p.stdin.write('/health\n');admin_client.p.stdin.flush();admin_client.expect('CHAT v0.1 audit=',prefix=True)
        snapshot=Path('/var/lib/ofp-server/diagnostics.json');wait_for(snapshot.exists)
        health=json.loads(snapshot.read_text());assert health['format']=='openfp-server-diagnostics-v1' and health['database_enabled']
        assert health['database_errors']==0 and 'owner_token' not in snapshot.read_text() and private not in snapshot.read_text()
        admin_client.p.stdin.write('/mute FixturePlayer 3s Chat abuse\n');admin_client.p.stdin.flush();admin_client.expect('CHAT FixturePlayer muted - Chat abuse (3 seconds)')
        target.p.stdin.write('MutedMarker\n');target.p.stdin.flush();target.expect('CHAT (muted for a while: not sent)')
        time.sleep(3.2);target.p.stdin.write('UnmutedMarker\n');target.p.stdin.flush();target.expect('CHAT UnmutedMarker')
        admin_client.p.stdin.write('/kick FixturePlayer fixture-reason\n');admin_client.p.stdin.flush();target.expect('FAILED KICKED')
        wait_for(lambda:subprocess.check_output(['mariadb','--batch','--skip-column-names','openfp_account_test','-e',"SELECT COUNT(*) FROM owned_server_events WHERE action='kick'"],text=True).strip()=='1')
        # Ban the player, then prove the owner and other accounts sharing this
        # loopback address retain access while the banned profile is rejected.
        banned=Client('FixturePlayer');banned.expect('JOINED');banned.expect('ADMIN 0')
        admin_client.p.stdin.write('/ban FixturePlayer repeated-fixture-reason\n');admin_client.p.stdin.flush();banned.expect('FAILED KICKED')
        wait_for(lambda:subprocess.check_output(['mariadb','--batch','--skip-column-names','openfp_account_test','-e',"SELECT COUNT(*) FROM owned_server_events WHERE action='ban'"],text=True).strip()=='1')
        assert subprocess.check_output(['mariadb','--batch','--skip-column-names','openfp_account_test','-e',"SELECT COUNT(*) FROM owned_server_events WHERE action IN ('mute','kick','ban') AND outcome<>'completed'"],text=True).strip()=='0'
        rejected=Client('FixturePlayer');rejected.expect('FAILED KICKED');rejected.close();banned.close()
        owner_client.close();time.sleep(.2);owner_client=Client('FixtureOwner');owner_client.expect('JOINED');owner_client.expect('ADMIN 1')
        manage('remove',admin['id']);admin_client.expect('ADMIN 0',30)
        owner_client.close();admin_client.close();target.close();time.sleep(.5)
        run(['systemctl','restart','ofp-server']);wait_for(lambda:any(s['name']=='Deployment fixture' for s in api(path='/api/?format=json')['servers']))
        again=Client('FixtureOwner');again.expect('JOINED');again.expect('ADMIN 1');again.close()
        assert credential.read_text()==private
        # Private mode accepts both profile types, still requiring the join password.
        run(['systemctl','stop','ofp-server'])
        deployed=Path('/etc/ofp-server/server.cfg');deployed.write_text(deployed.read_text().replace('public = yes','public = no'))
        run(['systemctl','start','ofp-server']);time.sleep(1)
        for cloud in [False,True]:
            good=Client('FixtureAdmin' if cloud else 'LocalPrivate',cloud);good.expect('JOINED');good.close();time.sleep(.2)
            bad=Client('FixtureAdmin' if cloud else 'LocalPrivate',cloud,'wrong');bad.expect('FAILED PASSWORD');bad.close()
        print('PASS: Linux install, systemd owner login, trusted HTTPS, UDP public/private admission, passwords, owner protection, live admin grants/revocation, durable history, temporary mutes, cloud friends/invitations and restart recovery.')
        print('Test log:',fixture/'deployment.log')
    finally:
        for c in clients:
            if c.p.poll() is None:c.p.terminate();c.p.wait(timeout=5)
        subprocess.run(['systemctl','stop','ofp-server'],stdout=log,stderr=log)
        if tls:tls.shutdown();tls.server_close()
        for p in processes:p.terminate();p.wait(timeout=5)
        hosts.write_bytes(before_hosts)
        if ca.exists():ca.unlink();subprocess.run(['update-ca-certificates'],stdout=log,stderr=log)
        if created_db:subprocess.run(['mariadb','-e','DROP DATABASE openfp_account_test'],stdout=log,stderr=log)
        log.close()
        print('Disposable VM fixture cleaned up; logs retained in',fixture)

if __name__=='__main__':main()
